// PLAN-movable-rig: animation/body_motion.hpp's torsoSkeletonPose, against its documented
// exactness, directions, rigidity and covariance. A non-finite field is undefined and not tested.
#include "src/unbound/animation/body_motion.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>

#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_deg = std::numbers::pi / 180.0;
// A test input, not a tuning value.
constexpr double k_angle = 0.3;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

std::array<Vec3<double>, 3> const k_aims = {aimDirFromYawPitch(0.0, 0.0),
                                            aimDirFromYawPitch(70.0 * k_deg, 25.0 * k_deg),
                                            aimDirFromYawPitch(215.0 * k_deg, -40.0 * k_deg)};

std::array<BodyMotion, 5> const k_motions = {
    BodyMotion{.root_pitch = k_angle}, BodyMotion{.root_roll = -k_angle},
    BodyMotion{.torso_pitch = k_angle}, BodyMotion{.head_pitch = -k_angle},
    BodyMotion{.root_pitch = -0.2, .root_roll = 0.25, .torso_pitch = 0.4, .head_pitch = 0.35}};

constexpr std::array<Bone, 8> k_root_bones = {
    Bone::k_pelvis,    Bone::k_abdomen,     Bone::k_left_thigh, Bone::k_left_shin,
    Bone::k_left_foot, Bone::k_right_thigh, Bone::k_right_shin, Bone::k_right_foot};

bool isRootBone(std::size_t i) {
    for (Bone const b : k_root_bones) {
        if (toUnderlying(b) == i) return true;
    }
    return false;
}

void expectVecNear(Vec3<Length> const& expected, Vec3<Length> const& actual, Length tolerance) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, tolerance);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, tolerance);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, tolerance);
}

void expectVecEq(Vec3<Length> const& expected, Vec3<Length> const& actual) {
    EXPECT_QUANTITY_EQ(expected.x, actual.x);
    EXPECT_QUANTITY_EQ(expected.y, actual.y);
    EXPECT_QUANTITY_EQ(expected.z, actual.z);
}

void expectDirNear(Vec3<double> const& expected, Vec3<double> const& actual, double tolerance) {
    EXPECT_NEAR(expected.x, actual.x, tolerance);
    EXPECT_NEAR(expected.y, actual.y, tolerance);
    EXPECT_NEAR(expected.z, actual.z, tolerance);
}

void expectDirEq(Vec3<double> const& expected, Vec3<double> const& actual) {
    EXPECT_EQ(expected.x, actual.x);
    EXPECT_EQ(expected.y, actual.y);
    EXPECT_EQ(expected.z, actual.z);
}

void expectSameAxes(BoneFrame const& expected, BoneFrame const& actual) {
    expectDirEq(expected.right, actual.right);
    expectDirEq(expected.forward, actual.forward);
    expectDirEq(expected.up, actual.up);
}

void expectSameFrame(BoneFrame const& expected, BoneFrame const& actual) {
    expectVecEq(expected.origin, actual.origin);
    expectSameAxes(expected, actual);
}

bool sameFrame(BoneFrame const& a, BoneFrame const& b) {
    return a.origin.x == b.origin.x && a.origin.y == b.origin.y && a.origin.z == b.origin.z &&
           a.right.x == b.right.x && a.right.y == b.right.y && a.right.z == b.right.z &&
           a.forward.x == b.forward.x && a.forward.y == b.forward.y && a.forward.z == b.forward.z &&
           a.up.x == b.up.x && a.up.y == b.up.y && a.up.z == b.up.z;
}

bool sameAxes(BoneFrame const& a, BoneFrame const& b) {
    BoneFrame a0 = a;
    a0.origin = b.origin;
    return sameFrame(a0, b);
}

Vec3<Length> feetOf(PlayerState const& state) {
    return Vec3<Length>{state.body.position.x, state.body.position.y, state.body.position.z};
}

PlayerState standing(suit::SuitType suit,
                     Vec3Point<ExactLength> const& feet = {1200 * mm, -700 * mm, 300 * mm}) {
    PlayerState state;
    state.suit_type = suit;
    state.body.position = feet;
    state.body.prev_position = state.body.position;
    return state;
}

BoneFrame const& bone(SkeletonPose const& pose, Bone b) { return pose.bones[toUnderlying(b)]; }

// --- zero motion ---

TEST(TorsoSkeletonPoseTest, TheZeroMotionIsTheRestPoseBitForBit) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            SkeletonPose const rest = restSkeletonPose(state, aim);
            SkeletonPose const posed = torsoSkeletonPose(state, aim, BodyMotion{});
            for (std::size_t i = 0; i < k_bone_count; ++i) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                expectSameFrame(rest.bones[i], posed.bones[i]);
            }
        }
    }
}

// --- which bones each field moves ---

TEST(TorsoSkeletonPoseTest, TorsoPitchMovesOnlyTheChestNeckHeadAndArmsAndKeepsTheChestOrigin) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            SkeletonPose const rest = restSkeletonPose(state, aim);
            for (double const p : {k_angle, -k_angle}) {
                SkeletonPose const posed = torsoSkeletonPose(state, aim, {.torso_pitch = p});
                for (std::size_t i = 0; i < k_bone_count; ++i) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                    if (isRootBone(i)) {
                        expectSameFrame(rest.bones[i], posed.bones[i]);
                    } else {
                        EXPECT_FALSE(sameAxes(rest.bones[i], posed.bones[i]));
                    }
                }
                expectVecEq(bone(rest, Bone::k_chest).origin, bone(posed, Bone::k_chest).origin);
            }
        }
    }
}

TEST(TorsoSkeletonPoseTest, HeadPitchChangesOnlyTheHeadsAxes) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            SkeletonPose const rest = restSkeletonPose(state, aim);
            for (double const p : {k_angle, -k_angle}) {
                SkeletonPose const posed = torsoSkeletonPose(state, aim, {.head_pitch = p});
                for (std::size_t i = 0; i < k_bone_count; ++i) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                    if (i == toUnderlying(Bone::k_head)) {
                        expectVecEq(rest.bones[i].origin, posed.bones[i].origin);
                        EXPECT_FALSE(sameAxes(rest.bones[i], posed.bones[i]));
                    } else {
                        expectSameFrame(rest.bones[i], posed.bones[i]);
                    }
                }
            }
        }
    }
}

// Head pitch on a moved body still changes only the head's axes: every other bone is the pose
// without it, and the head keeps its origin.
TEST(TorsoSkeletonPoseTest, HeadPitchOnAMovedBodyChangesOnlyTheHeadsAxes) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        BodyMotion const without{.root_pitch = 0.2, .root_roll = -0.15, .torso_pitch = 0.3};
        BodyMotion with = without;
        with.head_pitch = k_angle;
        SkeletonPose const a = torsoSkeletonPose(state, k_aims[1], without);
        SkeletonPose const b = torsoSkeletonPose(state, k_aims[1], with);
        for (std::size_t i = 0; i < k_bone_count; ++i) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
            if (i == toUnderlying(Bone::k_head)) {
                expectVecEq(a.bones[i].origin, b.bones[i].origin);
            } else {
                expectSameFrame(a.bones[i], b.bones[i]);
            }
        }
    }
}

TEST(TorsoSkeletonPoseTest, TheRootFieldsMoveEveryBone) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        SkeletonPose const rest = restSkeletonPose(state, k_aims[0]);
        for (BodyMotion const& m :
             {BodyMotion{.root_pitch = k_angle}, BodyMotion{.root_pitch = -k_angle},
              BodyMotion{.root_roll = k_angle}, BodyMotion{.root_roll = -k_angle}}) {
            SkeletonPose const posed = torsoSkeletonPose(state, k_aims[0], m);
            for (std::size_t i = 0; i < k_bone_count; ++i) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                EXPECT_FALSE(sameAxes(rest.bones[i], posed.bones[i]));
            }
        }
    }
}

// --- documented directions ---

TEST(TorsoSkeletonPoseTest, AForwardLeanMovesTheHeadForwardAndTheFeetBack) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            SkeletonPose const rest = restSkeletonPose(state, aim);
            Vec3<double> const fwd = bone(rest, Bone::k_pelvis).forward;
            for (double const sign : {1.0, -1.0}) {
                SkeletonPose const posed =
                    torsoSkeletonPose(state, aim, {.root_pitch = sign * k_angle});
                auto const along = [&](Bone b) {
                    return dot(bone(posed, b).origin - bone(rest, b).origin, fwd) * sign;
                };
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " sign " << sign);
                EXPECT_GT(along(Bone::k_head), 0.0 * mm);
                EXPECT_LT(along(Bone::k_left_foot), 0.0 * mm);
                EXPECT_LT(along(Bone::k_right_foot), 0.0 * mm);
            }
        }
    }
}

TEST(TorsoSkeletonPoseTest, ARightRollMovesTheHeadRight) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            SkeletonPose const rest = restSkeletonPose(state, aim);
            Vec3<double> const right = bone(rest, Bone::k_pelvis).right;
            for (double const sign : {1.0, -1.0}) {
                SkeletonPose const posed =
                    torsoSkeletonPose(state, aim, {.root_roll = sign * k_angle});
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " sign " << sign);
                EXPECT_GT(
                    dot(bone(posed, Bone::k_head).origin - bone(rest, Bone::k_head).origin, right) *
                        sign,
                    0.0 * mm);
            }
        }
    }
}

TEST(TorsoSkeletonPoseTest, AForwardBendMovesTheNeckForwardAndLeavesThePelvis) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            SkeletonPose const rest = restSkeletonPose(state, aim);
            Vec3<double> const fwd = bone(rest, Bone::k_chest).forward;
            for (double const sign : {1.0, -1.0}) {
                SkeletonPose const posed =
                    torsoSkeletonPose(state, aim, {.torso_pitch = sign * k_angle});
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " sign " << sign);
                EXPECT_GT(
                    dot(bone(posed, Bone::k_neck).origin - bone(rest, Bone::k_neck).origin, fwd) *
                        sign,
                    0.0 * mm);
                expectSameFrame(bone(rest, Bone::k_pelvis), bone(posed, Bone::k_pelvis));
            }
        }
    }
}

TEST(TorsoSkeletonPoseTest, LookingUpTiltsTheHeadsForwardUp) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            for (double const sign : {1.0, -1.0}) {
                SkeletonPose const posed =
                    torsoSkeletonPose(state, aim, {.head_pitch = sign * k_angle});
                BoneFrame const& chest = bone(posed, Bone::k_chest);
                BoneFrame const& head = bone(posed, Bone::k_head);
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " sign " << sign);
                EXPECT_GT(dot(head.forward, chest.up) * sign, 0.0);
                EXPECT_NEAR(dot(head.forward, chest.up), std::sin(sign * k_angle), 1e-12);
                expectDirNear(chest.right, head.right, 1e-12);
            }
        }
    }
}

// --- rigidity ---

TEST(TorsoSkeletonPoseTest, EveryFrameIsOrthonormalAndRightHanded) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            for (BodyMotion const& m : k_motions) {
                SkeletonPose const posed = torsoSkeletonPose(state, aim, m);
                for (std::size_t i = 0; i < k_bone_count; ++i) {
                    BoneFrame const& f = posed.bones[i];
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                    EXPECT_NEAR(magnitude(f.right), 1.0, 1e-12);
                    EXPECT_NEAR(magnitude(f.forward), 1.0, 1e-12);
                    EXPECT_NEAR(magnitude(f.up), 1.0, 1e-12);
                    EXPECT_NEAR(dot(f.right, f.forward), 0.0, 1e-12);
                    EXPECT_NEAR(dot(f.right, f.up), 0.0, 1e-12);
                    EXPECT_NEAR(dot(f.forward, f.up), 0.0, 1e-12);
                    expectDirNear(f.up, cross(f.right, f.forward), 1e-12);
                }
            }
        }
    }
}

TEST(TorsoSkeletonPoseTest, EveryBoneKeepsItsRestDistanceToItsParent) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            SkeletonPose const rest = restSkeletonPose(state, aim);
            for (BodyMotion const& m : k_motions) {
                SkeletonPose const posed = torsoSkeletonPose(state, aim, m);
                for (std::size_t i = 0; i < k_bone_count; ++i) {
                    std::optional<Bone> const parent = boneParent(static_cast<Bone>(i));
                    if (!parent.has_value()) continue;
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                    EXPECT_QUANTITY_NEAR(
                        magnitude(rest.bones[i].origin - bone(rest, *parent).origin),
                        magnitude(posed.bones[i].origin - bone(posed, *parent).origin), 1e-9 * mm);
                }
            }
        }
    }
}

// P0 = feet + (0, 0, shoulder_up): the point rigid with the pelvis that rests on P0 stays on P0.
TEST(TorsoSkeletonPoseTest, TheShoulderPointIsFixedUnderTheRootTransform) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        MilliMeterI32 const shoulder_up = suitGeometry(suit).body_proportions.shoulder_up;
        Vec3<Length> const p0 =
            feetOf(state) + Vec3<Length>{0.0 * mm, 0.0 * mm, MilliMeterF64{shoulder_up}};
        FrameOffsetMm const on_p0{.right = 0 * mm, .forward = 0 * mm, .up = shoulder_up};
        for (Vec3<double> const& aim : k_aims) {
            for (BodyMotion const& m : k_motions) {
                SkeletonPose const posed = torsoSkeletonPose(state, aim, m);
                SCOPED_TRACE(::testing::Message() << suit::name(suit));
                for (Bone const b : k_root_bones) {
                    expectVecNear(p0, restPointOn(suit, posed, b, on_p0), 1e-9 * mm);
                }
            }
        }
    }
}

// --- covariance ---

TEST(TorsoSkeletonPoseTest, MovingTheFeetTranslatesEveryOriginAndNoAxis) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const here = standing(suit, {0 * mm, 0 * mm, 0 * mm});
        PlayerState const there = standing(suit);
        Vec3<Length> const shift = feetOf(there) - feetOf(here);
        for (Vec3<double> const& aim : k_aims) {
            for (BodyMotion const& m : k_motions) {
                SkeletonPose const a = torsoSkeletonPose(here, aim, m);
                SkeletonPose const b = torsoSkeletonPose(there, aim, m);
                for (std::size_t i = 0; i < k_bone_count; ++i) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                    expectVecNear(a.bones[i].origin + shift, b.bones[i].origin, 1e-9 * mm);
                    expectSameAxes(a.bones[i], b.bones[i]);
                }
            }
        }
    }
}

TEST(TorsoSkeletonPoseTest, TurningTheHeadingRotatesTheWholePoseAboutTheVerticalThroughTheFeet) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        Vec3<Length> const feet = feetOf(state);
        for (BodyMotion const& m : k_motions) {
            SkeletonPose const base = torsoSkeletonPose(state, aimDirFromYawPitch(0.0, 0.0), m);
            for (double const turn_deg : {90.0, 225.0}) {
                double const c = std::cos(turn_deg * k_deg);
                double const s = std::sin(turn_deg * k_deg);
                auto const rp = [&](Vec3<Length> const& p) {
                    Vec3<Length> const d = p - feet;
                    return feet + Vec3<Length>{d.x * c - d.y * s, d.x * s + d.y * c, d.z};
                };
                auto const rd = [&](Vec3<double> const& v) {
                    return Vec3<double>{v.x * c - v.y * s, v.x * s + v.y * c, v.z};
                };
                SkeletonPose const turned =
                    torsoSkeletonPose(state, aimDirFromYawPitch(turn_deg * k_deg, 0.0), m);
                for (std::size_t i = 0; i < k_bone_count; ++i) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                    expectVecNear(rp(base.bones[i].origin), turned.bones[i].origin, 1e-6 * mm);
                    expectDirNear(rd(base.bones[i].right), turned.bones[i].right, 1e-9);
                    expectDirNear(rd(base.bones[i].forward), turned.bones[i].forward, 1e-9);
                    expectDirNear(rd(base.bones[i].up), turned.bones[i].up, 1e-9);
                }
            }
        }
    }
}

TEST(TorsoSkeletonPoseTest, OnlyTheHeadingOfTheAimMatters) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (BodyMotion const& m : k_motions) {
            SkeletonPose const level = torsoSkeletonPose(state, aimDirFromYawPitch(0.8, 0.0), m);
            SkeletonPose const pitched = torsoSkeletonPose(state, aimDirFromYawPitch(0.8, 0.7), m);
            for (std::size_t i = 0; i < k_bone_count; ++i) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                expectVecNear(level.bones[i].origin, pitched.bones[i].origin, 1e-9 * mm);
                expectDirNear(level.bones[i].right, pitched.bones[i].right, 1e-12);
                expectDirNear(level.bones[i].forward, pitched.bones[i].forward, 1e-12);
                expectDirNear(level.bones[i].up, pitched.bones[i].up, 1e-12);
            }
        }
    }
}

}  // namespace
}  // namespace unbound
