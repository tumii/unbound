/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The animation side of the ski board: skiLockLeanUp, the lock and preparing rules of
// bodyMotionTarget, the foot fields of approachBodyMotion, torsoSkeletonPose's foot rule,
// bodySoleFrame and promise F (animation/body_motion.hpp, body_motion_drive.hpp). Lean angles
// are used by name, never restated.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <utility>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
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
constexpr std::array<Vec3<double>, 4> k_axis_normals = {
    Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{-1.0, 0.0, 0.0}, Vec3<double>{0.0, 1.0, 0.0},
    Vec3<double>{0.0, -1.0, 0.0}};
Vec3<double> const k_world_up{0.0, 0.0, 1.0};

double angleBetween(Vec3<double> const& a, Vec3<double> const& b) {
    return std::acos(std::clamp(dot(a, b) / (magnitude(a) * magnitude(b)), -1.0, 1.0));
}

void expectVecNear(Vec3<double> const& a, Vec3<double> const& b, double tol) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}

void expectPointNear(Vec3<Length> const& a, Vec3<Length> const& b, Length tol) {
    EXPECT_QUANTITY_NEAR(a.x, b.x, tol);
    EXPECT_QUANTITY_NEAR(a.y, b.y, tol);
    EXPECT_QUANTITY_NEAR(a.z, b.z, tol);
}

void expectSameAxes(BoneFrame const& a, BoneFrame const& b, double tol) {
    expectVecNear(a.right, b.right, tol);
    expectVecNear(a.forward, b.forward, tol);
    expectVecNear(a.up, b.up, tol);
}

void expectOrthonormalRightHanded(BoneFrame const& f) {
    EXPECT_NEAR(magnitude(f.right), 1.0, 1e-12);
    EXPECT_NEAR(magnitude(f.forward), 1.0, 1e-12);
    EXPECT_NEAR(magnitude(f.up), 1.0, 1e-12);
    EXPECT_NEAR(dot(f.right, f.forward), 0.0, 1e-12);
    EXPECT_NEAR(dot(f.right, f.up), 0.0, 1e-12);
    EXPECT_NEAR(dot(f.forward, f.up), 0.0, 1e-12);
    expectVecNear(f.up, cross(f.right, f.forward), 1e-12);
}

PlayerState bodyOf(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    return state;
}

PlayerState lockedOn(suit::SuitType suit, Vec3<double> const& normal) {
    PlayerState state = bodyOf(suit);
    state.live.body.skiing = true;
    state.live.body.ski_locked = true;
    state.live.body.ski_normal = normal;
    return state;
}

WeaponAim aimAt(double yaw_deg, double pitch_deg) {
    Vec3<double> const frame = aimDirFromYawPitch(yaw_deg * k_deg, pitch_deg * k_deg);
    return WeaponAim{.frame = frame, .target = frame * (10'000.0 * mm)};
}

// The heading basis of a yaw (detail::headingBasis): forward the horizontal heading, right
// forward x up.
Vec3<double> headingRight(double yaw_deg) {
    return Vec3<double>{std::sin(yaw_deg * k_deg), -std::cos(yaw_deg * k_deg), 0.0};
}

Vec3<Length> feetOf(PlayerState const& s) {
    return Vec3<Length>{Length{s.live.body.position.x}, Length{s.live.body.position.y},
                        Length{s.live.body.position.z}};
}

Length shoulderUp(suit::SuitType suit) {
    return MilliMeterF64{suitGeometry(suit).body_proportions.shoulder_up};
}

double horizontalDistanceMm(Vec3<Length> const& a, Vec3<Length> const& b) {
    return std::hypot((a.x - b.x).numerical_value_in(mm), (a.y - b.y).numerical_value_in(mm));
}

// --- skiLockLeanUp ---

TEST(SkiLockLeanUpTest, NotLockedIsEmpty) {
    PlayerState state = bodyOf(suit::SuitType::k_medium);
    state.live.body.skiing = true;
    state.live.body.ski_normal = Vec3<double>{1.0, 0.0, 0.0};
    EXPECT_FALSE(skiLockLeanUp(state, k_ski_lock_body_lean).has_value());
    EXPECT_FALSE(skiLockLeanUp(state, k_ski_lock_foot_lean).has_value());
}

TEST(SkiLockLeanUpTest, ALockedNormalWithoutAHorizontalPartIsEmpty) {
    PlayerState const state = lockedOn(suit::SuitType::k_medium, k_world_up);
    EXPECT_FALSE(skiLockLeanUp(state, k_ski_lock_body_lean).has_value());
}

TEST(SkiLockLeanUpTest, TipsWorldUpByTheLeanAwayFromTheFace) {
    double const steep = 70.0 * k_deg;
    std::array<Vec3<double>, 5> const normals = {
        k_axis_normals[0], k_axis_normals[1], k_axis_normals[2], k_axis_normals[3],
        Vec3<double>{std::sin(steep) * 0.6, std::sin(steep) * 0.8, std::cos(steep)}};
    for (Vec3<double> const& n : normals) {
        PlayerState const state = lockedOn(suit::SuitType::k_light, n);
        Vec3<double> const n_h{n.x, n.y, 0.0};
        for (double const lean : {0.0, k_ski_lock_body_lean, k_ski_lock_foot_lean}) {
            std::optional<Vec3<double>> const up = skiLockLeanUp(state, lean);
            ASSERT_TRUE(up.has_value());
            EXPECT_NEAR(magnitude(*up), 1.0, 1e-12);
            EXPECT_NEAR(angleBetween(*up, k_world_up), lean, 1e-9) << lean;
            if (lean > 0.0) {
                Vec3<double> const h{up->x, up->y, 0.0};
                // Parallel to n_h: same direction, no cross component.
                EXPECT_GT(dot(h, n_h), 0.0) << lean;
                EXPECT_NEAR(magnitude(cross(normalized(h), normalized(n_h))), 0.0, 1e-9) << lean;
            }
        }
    }
}

TEST(SkiLockLeanUpTest, ZeroLeanIsWorldUp) {
    for (Vec3<double> const& n : k_axis_normals) {
        std::optional<Vec3<double>> const up =
            skiLockLeanUp(lockedOn(suit::SuitType::k_heavy, n), 0.0);
        ASSERT_TRUE(up.has_value());
        EXPECT_EQ(up->x, 0.0);
        EXPECT_EQ(up->y, 0.0);
        EXPECT_EQ(up->z, 1.0);
    }
}

TEST(SkiLockLeanUpTest, TheFootLeanExceedsTheBodyLean) {
    EXPECT_GT(k_ski_lock_foot_lean, k_ski_lock_body_lean);
    EXPECT_GT(k_ski_lock_body_lean, 0.0);
    EXPECT_LT(k_ski_lock_foot_lean, std::numbers::pi / 2.0);
}

// --- torsoSkeletonPose's foot rule ---

bool isFoot(std::size_t i) {
    return i == toUnderlying(Bone::k_left_foot) || i == toUnderlying(Bone::k_right_foot);
}

TEST(FootRuleTest, FootAnglesTurnOnlyTheFootAxes) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = bodyOf(suit);
        for (BodyMotion base : {BodyMotion{}, BodyMotion{.root_pitch = 0.2,
                                                         .root_roll = -0.15,
                                                         .torso_pitch = 0.1,
                                                         .head_pitch = 0.05,
                                                         .drop = 60.0 * mm}}) {
            SkeletonPose const without = torsoSkeletonPose(state, aimAt(30.0, 0.0).frame, base);
            BodyMotion turned = base;
            turned.foot_pitch = 0.4;
            turned.foot_roll = -0.6;
            SkeletonPose const with = torsoSkeletonPose(state, aimAt(30.0, 0.0).frame, turned);
            for (std::size_t i = 0; i < k_bone_count; ++i) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                expectPointNear(with.bones[i].origin, without.bones[i].origin, 1e-9 * mm);
                if (isFoot(i)) {
                    expectOrthonormalRightHanded(with.bones[i]);
                    EXPECT_GT(angleBetween(with.bones[i].up, without.bones[i].up), 0.1);
                } else {
                    expectSameAxes(with.bones[i], without.bones[i], 0.0);
                }
            }
            expectSameAxes(with.bones[toUnderlying(Bone::k_left_foot)],
                           with.bones[toUnderlying(Bone::k_right_foot)], 1e-12);
        }
    }
}

TEST(FootRuleTest, ZeroFootAnglesReproduceThePoseExactly) {
    PlayerState const state = bodyOf(suit::SuitType::k_heavy);
    BodyMotion const m{.root_pitch = 0.1, .root_roll = 0.2, .drop = 40.0 * mm};
    SkeletonPose const a = torsoSkeletonPose(state, aimAt(-60.0, 10.0).frame, m);
    BodyMotion zero = m;
    zero.foot_pitch = 0.0;
    zero.foot_roll = 0.0;
    zero.board_roll = 0.7;  // read by no pose
    SkeletonPose const b = torsoSkeletonPose(state, aimAt(-60.0, 10.0).frame, zero);
    for (std::size_t i = 0; i < k_bone_count; ++i) {
        EXPECT_QUANTITY_EQ(a.bones[i].origin.x, b.bones[i].origin.x);
        EXPECT_QUANTITY_EQ(a.bones[i].origin.z, b.bones[i].origin.z);
        expectSameAxes(a.bones[i], b.bones[i], 0.0);
    }
}

// --- bodySoleFrame ---

TEST(BodySoleFrameTest, ZeroMotionIsTheFeetFacingUpWithTheRightFootsAxes) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = bodyOf(suit);
        Vec3<double> const aim = aimAt(75.0, -20.0).frame;
        BoneFrame const sole = bodySoleFrame(state, aim, BodyMotion{});
        expectPointNear(sole.origin, feetOf(state), 1e-9 * mm);
        expectVecNear(sole.up, k_world_up, 1e-12);
        expectSameAxes(
            sole,
            torsoSkeletonPose(state, aim, BodyMotion{}).bones[toUnderlying(Bone::k_right_foot)],
            0.0);
    }
}

TEST(BodySoleFrameTest, AxesAreTheFootFrameAndTheOriginHangsShoulderUpBelowP0) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = bodyOf(suit);
        Vec3<double> const aim = aimAt(200.0, 15.0).frame;
        for (BodyMotion const m :
             {BodyMotion{.root_pitch = 0.3, .root_roll = -0.2, .foot_pitch = 0.5, .foot_roll = 0.4},
              BodyMotion{.root_pitch = -0.1, .root_roll = 0.35, .foot_pitch = -0.7}}) {
            BoneFrame const sole = bodySoleFrame(state, aim, m);
            SkeletonPose const pose = torsoSkeletonPose(state, aim, m);
            expectSameAxes(sole, pose.bones[toUnderlying(Bone::k_right_foot)], 1e-12);
            Vec3<Length> const p0 =
                feetOf(state) + Vec3<Length>{0.0 * mm, 0.0 * mm, shoulderUp(suit)};
            Vec3<double> const pelvis_up = pose.bones[toUnderlying(Bone::k_pelvis)].up;
            expectPointNear(sole.origin, p0 - pelvis_up * shoulderUp(suit), 1e-9 * mm);
            EXPECT_QUANTITY_NEAR(magnitude(sole.origin - p0), shoulderUp(suit), 1e-9 * mm);
        }
    }
}

TEST(BodySoleFrameTest, FootAnglesChangeTheAxesOnly) {
    PlayerState const state = bodyOf(suit::SuitType::k_medium);
    Vec3<double> const aim = aimAt(10.0, 0.0).frame;
    BodyMotion const base{.root_pitch = 0.2, .root_roll = 0.1};
    BodyMotion turned = base;
    turned.foot_pitch = 0.6;
    turned.foot_roll = -0.3;
    BoneFrame const a = bodySoleFrame(state, aim, base);
    BoneFrame const b = bodySoleFrame(state, aim, turned);
    expectPointNear(a.origin, b.origin, 1e-12 * mm);
    EXPECT_GT(angleBetween(a.up, b.up), 0.1);
}

TEST(BodySoleFrameTest, DropTorsoHeadStrideAndBoardRollChangeNothing) {
    PlayerState const state = bodyOf(suit::SuitType::k_light);
    Vec3<double> const aim = aimAt(-30.0, 20.0).frame;
    BodyMotion const base{
        .root_pitch = 0.15, .root_roll = -0.25, .foot_pitch = 0.3, .foot_roll = 0.2};
    BodyMotion other = base;
    other.drop = 80.0 * mm;
    other.torso_pitch = 0.4;
    other.head_pitch = -0.3;
    other.right_foot = {.right = 50.0 * mm, .forward = 200.0 * mm, .lift = 70.0 * mm};
    other.board_roll = 0.9;
    BoneFrame const a = bodySoleFrame(state, aim, base);
    BoneFrame const b = bodySoleFrame(state, aim, other);
    expectPointNear(a.origin, b.origin, 1e-12 * mm);
    expectSameAxes(a, b, 1e-12);
}

TEST(BodySoleFrameTest, TranslationMovesTheOriginOnly) {
    PlayerState const state = bodyOf(suit::SuitType::k_heavy);
    PlayerState moved = state;
    moved.live.body.position = Vec3Point<ExactLength>{-4000 * mm, 2500 * mm, 1700 * mm};
    Vec3<double> const aim = aimAt(135.0, 5.0).frame;
    BodyMotion const m{.root_pitch = 0.2, .root_roll = 0.3, .foot_pitch = 0.4, .foot_roll = -0.1};
    BoneFrame const a = bodySoleFrame(state, aim, m);
    BoneFrame const b = bodySoleFrame(moved, aim, m);
    expectSameAxes(a, b, 1e-12);
    expectPointNear(b.origin - a.origin, feetOf(moved) - feetOf(state), 1e-9 * mm);
}

// --- bodyMotionTarget: the lock ---

TEST(BodyMotionTargetLockTest, PelvisAndSoleTakeTheLockLeansAndTheBoardRollsInTheHeading) {
    for (suit::SuitType const suit : k_suits) {
        for (Vec3<double> const& n : k_axis_normals) {
            PlayerState const state = lockedOn(suit, n);
            Vec3<double> const u = *skiLockLeanUp(state, k_ski_lock_body_lean);
            Vec3<double> const b = *skiLockLeanUp(state, k_ski_lock_foot_lean);
            for (int yaw_step = 0; yaw_step < 8; ++yaw_step) {
                double const yaw = 45.0 * yaw_step;
                for (double const pitch : {-45.0, 0.0, 45.0}) {
                    SCOPED_TRACE(::testing::Message()
                                 << suit::name(suit) << " normal (" << n.x << ", " << n.y
                                 << ") yaw " << yaw << " pitch " << pitch);
                    WeaponAim const aim = aimAt(yaw, pitch);
                    BodyMotion const m = bodyMotionTarget(state, aim);
                    BoneFrame const pelvis =
                        torsoSkeletonPose(state, aim.frame, m).bones[toUnderlying(Bone::k_pelvis)];
                    BoneFrame const sole = bodySoleFrame(state, aim.frame, m);
                    expectVecNear(pelvis.up, u, 1e-9);
                    expectVecNear(sole.up, b, 1e-9);
                    EXPECT_GT(angleBetween(sole.up, k_world_up),
                              angleBetween(pelvis.up, k_world_up));
                    EXPECT_NEAR(m.board_roll, std::asin(dot(b, headingRight(yaw))), 1e-9);
                    EXPECT_QUANTITY_EQ(m.drop, crouchDrop(suit));
                }
            }
        }
    }
}

TEST(BodyMotionTargetLockTest, ThePelvisAndSoleLeanOutOfTheFaceAndTheSoleSitsOnTheFaceSide) {
    for (suit::SuitType const suit : k_suits) {
        for (Vec3<double> const& n : k_axis_normals) {
            PlayerState const state = lockedOn(suit, n);
            Vec3<double> const n_h{n.x, n.y, 0.0};
            for (int yaw_step = 0; yaw_step < 8; ++yaw_step) {
                for (double const pitch : {-45.0, 0.0, 45.0}) {
                    SCOPED_TRACE(::testing::Message()
                                 << suit::name(suit) << " normal (" << n.x << ", " << n.y
                                 << ") yaw " << 45 * yaw_step << " pitch " << pitch);
                    WeaponAim const aim = aimAt(45.0 * yaw_step, pitch);
                    BodyMotion const m = bodyMotionTarget(state, aim);
                    Vec3<double> const pelvis_up = torsoSkeletonPose(state, aim.frame, m)
                                                       .bones[toUnderlying(Bone::k_pelvis)]
                                                       .up;
                    BoneFrame const sole = bodySoleFrame(state, aim.frame, m);
                    EXPECT_GT(dot(Vec3<double>{pelvis_up.x, pelvis_up.y, 0.0}, n_h), 0.0);
                    EXPECT_GT(dot(Vec3<double>{sole.up.x, sole.up.y, 0.0}, n_h), 0.0);
                    // The face lies against -n_h: the sole origin is displaced toward it.
                    Vec3<Length> const off = sole.origin - feetOf(state);
                    EXPECT_LT(
                        off.x.numerical_value_in(mm) * n_h.x + off.y.numerical_value_in(mm) * n_h.y,
                        0.0);
                }
            }
        }
    }
}

TEST(BodyMotionTargetLockTest, AFaceOnTheRightRollsNegativeAndOnTheLeftPositive) {
    // Yaw 0 looks along +x, so the view's right is -y. A face on the right lies at -y and its
    // outward normal is +y; a face on the left the mirror.
    BodyMotion const right = bodyMotionTarget(
        lockedOn(suit::SuitType::k_medium, Vec3<double>{0.0, 1.0, 0.0}), aimAt(0.0, 0.0));
    EXPECT_LT(right.root_roll, 0.0);
    EXPECT_LT(right.board_roll, 0.0);
    BodyMotion const left = bodyMotionTarget(
        lockedOn(suit::SuitType::k_medium, Vec3<double>{0.0, -1.0, 0.0}), aimAt(0.0, 0.0));
    EXPECT_GT(left.root_roll, 0.0);
    EXPECT_GT(left.board_roll, 0.0);
}

TEST(BodyMotionTargetLockTest, LookingAlongTheFaceRollsAndLookingAtItPitches) {
    // Face normal -y (the face is on +y): yaw 0 looks along it, yaw 90 at it.
    PlayerState const state = lockedOn(suit::SuitType::k_medium, Vec3<double>{0.0, -1.0, 0.0});
    BodyMotion const along = bodyMotionTarget(state, aimAt(0.0, 0.0));
    EXPECT_NEAR(along.root_pitch, 0.0, 1e-12);
    EXPECT_NE(along.root_roll, 0.0);
    EXPECT_NE(along.board_roll, 0.0);
    BodyMotion const at = bodyMotionTarget(state, aimAt(90.0, 0.0));
    EXPECT_NEAR(at.root_roll, 0.0, 1e-12);
    EXPECT_NE(at.root_pitch, 0.0);
    EXPECT_NEAR(at.board_roll, 0.0, 1e-12);
}

TEST(BodyMotionTargetLockTest, ALockedBodyHasNoFlightLean) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState fast = lockedOn(suit, Vec3<double>{-1.0, 0.0, 0.0});
        PlayerState still = fast;
        fast.live.body.velocity = Vec3<ExactSpeed>{0 * mm / s, 20'000 * mm / s, -3'000 * mm / s};
        BodyMotion const a = bodyMotionTarget(fast, aimAt(90.0, 0.0));
        BodyMotion const b = bodyMotionTarget(still, aimAt(90.0, 0.0));
        EXPECT_NEAR(a.root_pitch, b.root_pitch, 1e-12) << suit::name(suit);
        EXPECT_NEAR(a.root_roll, b.root_roll, 1e-12) << suit::name(suit);
    }
}

// --- bodyMotionTarget: preparing and the rest ---

TEST(BodyMotionTargetPreparingTest, PreparingHasNoFlightLeanAndCrouches) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = bodyOf(suit);
        state.live.body.velocity = Vec3<ExactSpeed>{0 * mm / s, 20'000 * mm / s, -2'000 * mm / s};
        BodyMotion const flying = bodyMotionTarget(state, aimAt(0.0, 0.0));
        EXPECT_NE(flying.root_roll, 0.0) << suit::name(suit);
        EXPECT_QUANTITY_EQ(flying.drop, 0.0 * mm);
        AgentPresentation presentation;
        presentation.ski_preparing = true;
        BodyMotion const preparing = bodyMotionTarget(state, aimAt(0.0, 0.0), presentation);
        EXPECT_EQ(preparing.root_pitch, 0.0) << suit::name(suit);
        EXPECT_EQ(preparing.root_roll, 0.0) << suit::name(suit);
        EXPECT_QUANTITY_EQ(preparing.drop, crouchDrop(suit));
        EXPECT_EQ(preparing.foot_pitch, 0.0);
        EXPECT_EQ(preparing.foot_roll, 0.0);
        EXPECT_EQ(preparing.board_roll, 0.0);
    }
}

TEST(BodyMotionTargetPreparingTest, NotLockedTheFeetAndBoardAreLevel) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState flying = bodyOf(suit);
        flying.live.body.velocity = Vec3<ExactSpeed>{15'000 * mm / s, -9'000 * mm / s, 0 * mm / s};
        PlayerState skiing = bodyOf(suit);
        skiing.live.body.skiing = true;
        skiing.live.body.grounded = true;
        skiing.live.body.ski_normal = Vec3<double>{-1.0, 0.0, 0.0};  // riding a face, not locked
        PlayerState supported = bodyOf(suit);
        supported.live.body.ski_normal = Vec3<double>{0.0, 1.0, 0.0};
        AgentPresentation on_structure;
        on_structure.structure_supported = true;
        for (auto const& [state, presentation] :
             {std::pair{flying, AgentPresentation{}}, std::pair{skiing, AgentPresentation{}},
              std::pair{supported, on_structure}}) {
            for (double const pitch : {-45.0, 0.0, 45.0}) {
                BodyMotion const m = bodyMotionTarget(state, aimAt(30.0, pitch), presentation);
                EXPECT_EQ(m.foot_pitch, 0.0) << suit::name(suit);
                EXPECT_EQ(m.foot_roll, 0.0) << suit::name(suit);
                EXPECT_EQ(m.board_roll, 0.0) << suit::name(suit);
            }
        }
    }
}

// --- approachBodyMotion: the foot fields ---

TEST(ApproachBodyMotionFeetTest, FootAndBoardFieldsBlendWithTheSharedShare) {
    BodyMotion const from{
        .root_pitch = 0.1, .foot_pitch = -0.2, .foot_roll = 0.3, .board_roll = -0.4};
    BodyMotion const to{.root_pitch = 0.5, .foot_pitch = 0.6, .foot_roll = -0.5, .board_roll = 0.4};
    for (std::int64_t const elapsed : {std::int64_t{5'000'000}, std::int64_t{60'000'000}}) {
        BodyMotion const m = approachBodyMotion(from, to, elapsed);
        double const share = (m.root_pitch - from.root_pitch) / (to.root_pitch - from.root_pitch);
        ASSERT_GT(share, 0.0);
        ASSERT_LT(share, 1.0);
        EXPECT_NEAR((m.foot_pitch - from.foot_pitch) / (to.foot_pitch - from.foot_pitch), share,
                    1e-12);
        EXPECT_NEAR((m.foot_roll - from.foot_roll) / (to.foot_roll - from.foot_roll), share, 1e-12);
        EXPECT_NEAR((m.board_roll - from.board_roll) / (to.board_roll - from.board_roll), share,
                    1e-12);
    }
    BodyMotion const none = approachBodyMotion(from, to, 0);
    EXPECT_EQ(none.foot_pitch, from.foot_pitch);
    EXPECT_EQ(none.foot_roll, from.foot_roll);
    EXPECT_EQ(none.board_roll, from.board_roll);
}

// --- promise F ---

TEST(PromiseFTest, UnderTheLockTargetTheSoleAndHeadStayWithinTheCapsuleRadius) {
    for (suit::SuitType const suit : k_suits) {
        double const radius_mm = MilliMeterF64{suit::describe(suit).radius}.numerical_value_in(mm);
        for (Vec3<double> const& n : k_axis_normals) {
            PlayerState const state = lockedOn(suit, n);
            for (int yaw_step = 0; yaw_step < 8; ++yaw_step) {
                for (int pitch = -45; pitch <= 45; pitch += 15) {
                    WeaponAim const aim = aimAt(45.0 * yaw_step, pitch);
                    BodyMotion const m = bodyMotionTarget(state, aim);
                    SCOPED_TRACE(::testing::Message()
                                 << suit::name(suit) << " normal (" << n.x << ", " << n.y
                                 << ") yaw " << 45 * yaw_step << " pitch " << pitch);
                    EXPECT_LT(horizontalDistanceMm(bodySoleFrame(state, aim.frame, m).origin,
                                                   feetOf(state)),
                              radius_mm);
                    EXPECT_LT(horizontalDistanceMm(torsoSkeletonPose(state, aim.frame, m)
                                                       .bones[toUnderlying(Bone::k_head)]
                                                       .origin,
                                                   feetOf(state)),
                              radius_mm);
                }
            }
        }
    }
}

// --- skiLockBoardUp: a steered board turns within the face ---

// Sample tilts, up to the steepest a steered lock line takes; never a statement of that angle.
constexpr std::array<double, 7> k_tilts_deg = {-45.0, -30.0, -10.0, 0.0, 10.0, 30.0, 45.0};

// A lock face with its plan direction along -x: `z` is dot(normal, up).
Vec3<double> faceWith(double z) { return Vec3<double>{-std::sqrt(1.0 - z * z), 0.0, z}; }
constexpr std::array<double, 3> k_face_zs = {0.0, 0.4999, -0.03};  // plumb, 60 deg, overhanging

Vec3<double> tiltedLine(Vec3<double> const& n, double tilt_deg) {
    Vec3<double> const level = normalized(cross(k_world_up, n));
    Vec3<double> const m = normalized(k_world_up - n * dot(k_world_up, n));
    return level * std::cos(tilt_deg * k_deg) + m * std::sin(tilt_deg * k_deg);
}

PlayerState tiltedOn(suit::SuitType suit, Vec3<double> const& n, double tilt_deg) {
    PlayerState state = lockedOn(suit, n);
    state.live.body.ski_heading = tiltedLine(n, tilt_deg);
    return state;
}

TEST(SkiLockBoardUpTest, IsEmptyExactlyWhenTheLeanIs) {
    PlayerState unlocked = tiltedOn(suit::SuitType::k_medium, faceWith(0.0), 30.0);
    unlocked.live.body.ski_locked = false;
    EXPECT_FALSE(skiLockBoardUp(unlocked).has_value());
    EXPECT_FALSE(skiLockBoardUp(lockedOn(suit::SuitType::k_medium, k_world_up)).has_value());
    EXPECT_TRUE(
        skiLockBoardUp(tiltedOn(suit::SuitType::k_medium, faceWith(0.0), 30.0)).has_value());
}

TEST(SkiLockBoardUpTest, IsUnitPerpendicularToTheLineAtTheLevelBoardsAngleToTheFace) {
    for (double const z : k_face_zs) {
        Vec3<double> const n = faceWith(z);
        for (double const tilt : k_tilts_deg) {
            SCOPED_TRACE(::testing::Message() << "z " << z << " tilt " << tilt);
            PlayerState const state = tiltedOn(suit::SuitType::k_light, n, tilt);
            std::optional<Vec3<double>> const board = skiLockBoardUp(state);
            std::optional<Vec3<double>> const level = skiLockLeanUp(state, k_ski_lock_foot_lean);
            ASSERT_TRUE(board.has_value());
            ASSERT_TRUE(level.has_value());
            EXPECT_NEAR(magnitude(*board), 1.0, 1e-12);
            EXPECT_NEAR(dot(*board, state.live.body.ski_heading), 0.0, 1e-12);
            EXPECT_NEAR(dot(*board, n), dot(*level, n), 1e-12);
        }
    }
}

TEST(SkiLockBoardUpTest, ALevelHeadingGivesTheLevelBoardAndNoHeadingExactly) {
    for (double const z : k_face_zs) {
        PlayerState state = tiltedOn(suit::SuitType::k_heavy, faceWith(z), 0.0);
        std::optional<Vec3<double>> const level = skiLockLeanUp(state, k_ski_lock_foot_lean);
        ASSERT_TRUE(level.has_value());
        expectVecNear(*skiLockBoardUp(state), *level, 1e-12);
        state.live.body.ski_heading = Vec3<double>{};
        Vec3<double> const none = *skiLockBoardUp(state);
        EXPECT_EQ(none.x, level->x);
        EXPECT_EQ(none.y, level->y);
        EXPECT_EQ(none.z, level->z);
    }
}

TEST(SkiLockBoardUpTest, ANegatedHeadingGivesTheSameBoard) {
    for (double const z : k_face_zs) {
        for (double const tilt : k_tilts_deg) {
            PlayerState state = tiltedOn(suit::SuitType::k_medium, faceWith(z), tilt);
            Vec3<double> const forward = *skiLockBoardUp(state);
            state.live.body.ski_heading = state.live.body.ski_heading * -1.0;
            expectVecNear(*skiLockBoardUp(state), forward, 1e-12);
        }
    }
}

TEST(BodyMotionTargetSteerTest, TheSoleTakesTheBoardAndTheRollIgnoresTheTilt) {
    for (double const z : k_face_zs) {
        for (int yaw_step = 0; yaw_step < 8; ++yaw_step) {
            WeaponAim const aim = aimAt(45.0 * yaw_step, 15.0);
            double const level_roll =
                bodyMotionTarget(tiltedOn(suit::SuitType::k_medium, faceWith(z), 0.0), aim)
                    .board_roll;
            for (double const tilt : k_tilts_deg) {
                SCOPED_TRACE(::testing::Message()
                             << "z " << z << " yaw " << 45 * yaw_step << " tilt " << tilt);
                PlayerState const state = tiltedOn(suit::SuitType::k_medium, faceWith(z), tilt);
                BodyMotion const m = bodyMotionTarget(state, aim);
                expectVecNear(bodySoleFrame(state, aim.frame, m).up, *skiLockBoardUp(state), 1e-9);
                EXPECT_NEAR(m.board_roll, level_roll, 1e-12);
            }
        }
    }
}

TEST(BodyMotionTargetSteerTest, TheTargetDoesNotJumpAcrossALineFlip) {
    WeaponAim const aim = aimAt(30.0, 0.0);
    for (double const tilt : k_tilts_deg) {
        PlayerState state = tiltedOn(suit::SuitType::k_light, faceWith(0.0), tilt);
        BodyMotion const before = bodyMotionTarget(state, aim);
        state.live.body.ski_heading = state.live.body.ski_heading * -1.0;
        BodyMotion const after = bodyMotionTarget(state, aim);
        EXPECT_NEAR(after.root_pitch, before.root_pitch, 1e-12) << tilt;
        EXPECT_NEAR(after.root_roll, before.root_roll, 1e-12) << tilt;
        EXPECT_NEAR(after.foot_pitch, before.foot_pitch, 1e-12) << tilt;
        EXPECT_NEAR(after.foot_roll, before.foot_roll, 1e-12) << tilt;
        EXPECT_NEAR(after.board_roll, before.board_roll, 1e-12) << tilt;
    }
}

TEST(PromiseFTest, ATiltedLineKeepsTheSoleAndHeadWithinTheCapsuleRadius) {
    for (suit::SuitType const suit : k_suits) {
        double const radius_mm = MilliMeterF64{suit::describe(suit).radius}.numerical_value_in(mm);
        for (Vec3<double> const& n : k_axis_normals) {
            for (double const tilt : {-45.0, 45.0}) {
                PlayerState const state = tiltedOn(suit, n, tilt);
                for (int yaw_step = 0; yaw_step < 8; ++yaw_step) {
                    for (int pitch = -45; pitch <= 45; pitch += 15) {
                        WeaponAim const aim = aimAt(45.0 * yaw_step, pitch);
                        BodyMotion const m = bodyMotionTarget(state, aim);
                        SCOPED_TRACE(::testing::Message()
                                     << suit::name(suit) << " tilt " << tilt << " yaw "
                                     << 45 * yaw_step << " pitch " << pitch);
                        EXPECT_LT(horizontalDistanceMm(bodySoleFrame(state, aim.frame, m).origin,
                                                       feetOf(state)),
                                  radius_mm);
                        EXPECT_LT(horizontalDistanceMm(torsoSkeletonPose(state, aim.frame, m)
                                                           .bones[toUnderlying(Bone::k_head)]
                                                           .origin,
                                                       feetOf(state)),
                                  radius_mm);
                    }
                }
            }
        }
    }
}

// --- promise G ---

// The left side of promise G's inequality for `suit` at `body_lean`, minus its right side, in mm.
double promiseGExcessMm(suit::SuitType suit, double body_lean) {
    Length const radius = MilliMeterF64{suit::describe(suit).radius};
    Length const lens_height = Length{k_ski_layer} - 10.0 * mm;  // the render tuning's surface gap
    Length const lhs = shoulderUp(suit) * std::sin(body_lean) +
                       radius * std::cos(k_ski_lock_foot_lean) +
                       lens_height / 2.0 * std::sin(k_ski_lock_foot_lean);
    return (lhs - (radius + Length{k_ski_layer})).numerical_value_in(mm);
}

TEST(PromiseGTest, TheLockBoardStaysWithinTheSkiLayerForEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_LE(promiseGExcessMm(suit, k_ski_lock_body_lean), 0.0) << suit::name(suit);
    }
}

TEST(PromiseGTest, OneDegreeMoreBodyLeanBreaksItForSomeSuit) {
    bool broken = false;
    for (suit::SuitType const suit : k_suits) {
        broken =
            broken || promiseGExcessMm(suit, k_ski_lock_body_lean + k_body_motion_degree) > 0.0;
    }
    EXPECT_TRUE(broken);
}

// --- the board lean is the sim's, and the foot lift ---

TEST(SkiLockFootLeanTest, IsTheSimsBoardLean) {
    EXPECT_EQ(k_ski_lock_foot_lean, k_ski_lock_board_lean);
}

TEST(MaxSkiFootLiftTest, IsPositiveAndTheLegShareOfTheRestLeg) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_GT(maxSkiFootLift(suit), 0.0 * mm) << suit::name(suit);
        EXPECT_QUANTITY_NEAR(maxSkiFootLift(suit), restLegLength(suit) * k_ski_foot_lift_leg_share,
                             1e-9 * mm)
            << suit::name(suit);
    }
}

struct LegOf {
    Bone thigh;
    Bone shin;
    Bone foot;
};
constexpr std::array<LegOf, 2> k_leg_bones = {
    LegOf{Bone::k_left_thigh, Bone::k_left_shin, Bone::k_left_foot},
    LegOf{Bone::k_right_thigh, Bone::k_right_shin, Bone::k_right_foot}};

bool isLeg(std::size_t i) {
    for (LegOf const& leg : k_leg_bones) {
        if (i == toUnderlying(leg.thigh) || i == toUnderlying(leg.shin) ||
            i == toUnderlying(leg.foot)) {
            return true;
        }
    }
    return false;
}

// How far `knee` lies ahead, along `forward`, of the line from `hip` to `ankle`.
Length kneeAheadOf(Vec3<Length> const& hip, Vec3<Length> const& knee, Vec3<Length> const& ankle,
                   Vec3<double> const& forward) {
    Vec3<Length> const line = ankle - hip;
    Length const len = magnitude(line);
    Vec3<double> const along{(line.x / len).numerical_value_in(mp_units::one),
                             (line.y / len).numerical_value_in(mp_units::one),
                             (line.z / len).numerical_value_in(mp_units::one)};
    Vec3<Length> const rel = knee - hip;
    return dot(rel - along * dot(rel, along), forward);
}

// The skiing crouch, alone and with a lean and turned feet.
std::array<BodyMotion, 2> footLiftBases(suit::SuitType suit) {
    return {BodyMotion{.drop = crouchDrop(suit)}, BodyMotion{.root_pitch = 0.15,
                                                             .root_roll = -0.2,
                                                             .torso_pitch = 0.1,
                                                             .drop = crouchDrop(suit),
                                                             .foot_pitch = 0.2,
                                                             .foot_roll = -0.3}};
}

TEST(FootLiftTest, RaisesBothAnklesAlongUpWithTheHipsAndUpperBodyFixed) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = bodyOf(suit);
        Vec3<double> const aim = aimAt(40.0, 10.0).frame;
        for (BodyMotion const& base : footLiftBases(suit)) {
            SkeletonPose const flat = torsoSkeletonPose(state, aim, base);
            Vec3<double> const up = flat.bones[toUnderlying(Bone::k_pelvis)].up;
            for (Length const lift : {maxSkiFootLift(suit) / 2.0, maxSkiFootLift(suit)}) {
                BodyMotion lifted = base;
                lifted.foot_lift = lift;
                SkeletonPose const posed = torsoSkeletonPose(state, aim, lifted);
                for (std::size_t i = 0; i < k_bone_count; ++i) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                    if (isLeg(i)) continue;
                    expectPointNear(posed.bones[i].origin, flat.bones[i].origin, 1e-9 * mm);
                    expectSameAxes(posed.bones[i], flat.bones[i], 1e-12);
                }
                for (LegOf const& leg : k_leg_bones) {
                    SCOPED_TRACE(::testing::Message()
                                 << suit::name(suit) << " lift " << lift.numerical_value_in(mm));
                    BoneFrame const& hip = posed.bones[toUnderlying(leg.thigh)];
                    BoneFrame const& foot = posed.bones[toUnderlying(leg.foot)];
                    expectPointNear(hip.origin, flat.bones[toUnderlying(leg.thigh)].origin,
                                    1e-9 * mm);
                    expectPointNear(foot.origin,
                                    flat.bones[toUnderlying(leg.foot)].origin + up * lift,
                                    1e-6 * mm);
                    // The foot angles still only turn the foot: its axes are the unlifted ones.
                    expectSameAxes(foot, flat.bones[toUnderlying(leg.foot)], 1e-12);
                }
            }
        }
    }
}

TEST(FootLiftTest, TheKneesBendDeeperAndTheLegKeepsItsSegments) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = bodyOf(suit);
        Vec3<double> const aim = aimAt(-75.0, 0.0).frame;
        SkeletonPose const rest = restSkeletonPose(state, aim);
        for (BodyMotion const& base : footLiftBases(suit)) {
            SkeletonPose const flat = torsoSkeletonPose(state, aim, base);
            BodyMotion lifted = base;
            lifted.foot_lift = maxSkiFootLift(suit);
            SkeletonPose const posed = torsoSkeletonPose(state, aim, lifted);
            Vec3<double> const forward = flat.bones[toUnderlying(Bone::k_pelvis)].forward;
            for (LegOf const& leg : k_leg_bones) {
                SCOPED_TRACE(suit::name(suit));
                auto const at = [&](SkeletonPose const& p, Bone b) {
                    return p.bones[toUnderlying(b)].origin;
                };
                EXPECT_GT(kneeAheadOf(at(posed, leg.thigh), at(posed, leg.shin),
                                      at(posed, leg.foot), forward),
                          kneeAheadOf(at(flat, leg.thigh), at(flat, leg.shin), at(flat, leg.foot),
                                      forward));
                EXPECT_LT(magnitude(at(posed, leg.foot) - at(posed, leg.thigh)),
                          magnitude(at(flat, leg.foot) - at(flat, leg.thigh)));
                EXPECT_QUANTITY_NEAR(magnitude(at(rest, leg.shin) - at(rest, leg.thigh)),
                                     magnitude(at(posed, leg.shin) - at(posed, leg.thigh)),
                                     1e-6 * mm);
                EXPECT_QUANTITY_NEAR(magnitude(at(rest, leg.foot) - at(rest, leg.shin)),
                                     magnitude(at(posed, leg.foot) - at(posed, leg.shin)),
                                     1e-6 * mm);
            }
        }
    }
}

// k_ski_foot_lift_leg_share: on top of the crouch, the full lift leaves the hip-to-ankle distance
// above half the leg.
TEST(FootLiftTest, TheFullLiftOnTheCrouchLeavesMoreThanHalfTheLeg) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = bodyOf(suit);
        SkeletonPose const posed = torsoSkeletonPose(
            state, aimAt(0.0, 0.0).frame,
            BodyMotion{.drop = crouchDrop(suit), .foot_lift = maxSkiFootLift(suit)});
        for (LegOf const& leg : k_leg_bones) {
            EXPECT_GT(magnitude(posed.bones[toUnderlying(leg.foot)].origin -
                                posed.bones[toUnderlying(leg.thigh)].origin),
                      restLegLength(suit) / 2.0)
                << suit::name(suit);
        }
    }
}

TEST(FootLiftTest, ALiftAloneRaisesTheFeetWithoutMovingTheUpperBody) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = bodyOf(suit);
        Vec3<double> const aim = aimAt(120.0, -15.0).frame;
        SkeletonPose const rest = torsoSkeletonPose(state, aim, BodyMotion{});
        SkeletonPose const posed =
            torsoSkeletonPose(state, aim, BodyMotion{.foot_lift = maxSkiFootLift(suit) / 2.0});
        for (std::size_t i = 0; i < k_bone_count; ++i) {
            if (isLeg(i)) continue;
            expectPointNear(posed.bones[i].origin, rest.bones[i].origin, 1e-9 * mm);
        }
        for (LegOf const& leg : k_leg_bones) {
            EXPECT_QUANTITY_NEAR(
                posed.bones[toUnderlying(leg.foot)].origin.z,
                rest.bones[toUnderlying(leg.foot)].origin.z + maxSkiFootLift(suit) / 2.0, 1e-6 * mm)
                << suit::name(suit);
        }
    }
}

TEST(BodySoleFrameTest, TheFootLiftChangesNothing) {
    PlayerState const state = bodyOf(suit::SuitType::k_medium);
    Vec3<double> const aim = aimAt(60.0, 5.0).frame;
    BodyMotion const base{.root_pitch = 0.1, .root_roll = 0.2, .foot_pitch = 0.3, .foot_roll = 0.1};
    BodyMotion lifted = base;
    lifted.foot_lift = maxSkiFootLift(suit::SuitType::k_medium);
    BoneFrame const a = bodySoleFrame(state, aim, base);
    BoneFrame const b = bodySoleFrame(state, aim, lifted);
    expectPointNear(a.origin, b.origin, 1e-12 * mm);
    expectSameAxes(a, b, 1e-12);
}

TEST(BodyMotionTargetFootLiftTest, IsAlwaysZero) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState skiing = bodyOf(suit);
        skiing.live.body.skiing = true;
        skiing.live.body.grounded = true;
        skiing.live.body.ski_normal = k_world_up;
        AgentPresentation preparing;
        preparing.ski_preparing = true;
        PlayerState flying = bodyOf(suit);
        flying.live.body.velocity = Vec3<ExactSpeed>{9'000 * mm / s, 0 * mm / s, -4'000 * mm / s};
        for (auto const& [state, presentation] :
             {std::pair{bodyOf(suit), AgentPresentation{}}, std::pair{skiing, AgentPresentation{}},
              std::pair{bodyOf(suit), preparing}, std::pair{flying, AgentPresentation{}},
              std::pair{lockedOn(suit, k_axis_normals[0]), AgentPresentation{}}}) {
            for (double const pitch : {-45.0, 0.0, 45.0}) {
                EXPECT_QUANTITY_EQ(
                    bodyMotionTarget(state, aimAt(30.0, pitch), presentation).foot_lift, 0.0 * mm)
                    << suit::name(suit);
            }
        }
    }
}

TEST(ApproachBodyMotionFeetTest, TheFootLiftBlendsWithTheSharedShare) {
    BodyMotion const from{.root_pitch = 0.1, .foot_lift = 10.0 * mm};
    BodyMotion const to{.root_pitch = 0.5, .foot_lift = 90.0 * mm};
    for (std::int64_t const elapsed : {std::int64_t{5'000'000}, std::int64_t{60'000'000}}) {
        BodyMotion const m = approachBodyMotion(from, to, elapsed);
        double const share = (m.root_pitch - from.root_pitch) / (to.root_pitch - from.root_pitch);
        ASSERT_GT(share, 0.0);
        ASSERT_LT(share, 1.0);
        EXPECT_NEAR(((m.foot_lift - from.foot_lift) / (to.foot_lift - from.foot_lift))
                        .numerical_value_in(mp_units::one),
                    share, 1e-12);
    }
    EXPECT_QUANTITY_EQ(approachBodyMotion(from, to, 0).foot_lift, from.foot_lift);
}

}  // namespace
}  // namespace unbound
