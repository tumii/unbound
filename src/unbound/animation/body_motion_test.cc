/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// animation/body_motion.hpp's torsoSkeletonPose, against its documented
// exactness, directions, rigidity and covariance. A non-finite field is undefined and not tested.
#include "src/unbound/animation/body_motion.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <utility>

#include "src/unbound/animation/gait.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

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

// Whether the waist bend of `m` (a nonzero torso pitch) moves the abdomen and changes the
// abdomen's and the chest's distances to their parents (torsoSkeletonPose's waist rule).
bool bendsAtTheWaist(BodyMotion const& m, std::size_t i) {
    return m.torso_pitch != 0.0 &&
           (i == toUnderlying(Bone::k_abdomen) || i == toUnderlying(Bone::k_chest));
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
    return Vec3<Length>{state.live.body.position.x, state.live.body.position.y,
                        state.live.body.position.z};
}

PlayerState standing(suit::SuitType suit,
                     Vec3Point<ExactLength> const& feet = {1200 * mm, -700 * mm, 300 * mm}) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = feet;
    state.live.body.prev_position = state.live.body.position;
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

// The torso bends at the waist.
// The abdomen turns about its bottom edge away from the bend and the chest about its own bottom
// edge away from the bend, which rests in the plane of the bent abdomen's top face; the pelvis and
// the legs stay.
TEST(TorsoSkeletonPoseTest, TorsoPitchBendsAtTheWaistAndMovesOnlyTheUpperBody) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        BodyProportions const& p = suitGeometry(suit).body_proportions;
        Skeleton const& skeleton = suitSkeleton(suit);
        FrameOffsetMm const j_abdomen = skeleton.joint[toUnderlying(Bone::k_abdomen)];
        FrameOffsetMm const j_chest = skeleton.joint[toUnderlying(Bone::k_chest)];
        for (Vec3<double> const& aim : k_aims) {
            SkeletonPose const rest = restSkeletonPose(state, aim);
            for (double const pitch : {k_angle, -k_angle}) {
                SkeletonPose const posed = torsoSkeletonPose(state, aim, {.torso_pitch = pitch});
                for (std::size_t i = 0; i < k_bone_count; ++i) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                    if (isRootBone(i) && i != toUnderlying(Bone::k_abdomen)) {
                        expectSameFrame(rest.bones[i], posed.bones[i]);
                    } else {
                        EXPECT_FALSE(sameAxes(rest.bones[i], posed.bones[i]));
                    }
                }
                double const s = pitch > 0.0 ? 1.0 : -1.0;
                Length const a = MilliMeterF64{p.abdomen.half_forward} * s;
                Length const c = MilliMeterF64{p.chest.half_forward} * s;
                BoneFrame const& abdomen = bone(posed, Bone::k_abdomen);
                BoneFrame const& chest = bone(posed, Bone::k_chest);
                BoneFrame const& rest_abdomen = bone(rest, Bone::k_abdomen);
                expectVecNear(rest_abdomen.origin - rest_abdomen.forward * a,
                              abdomen.origin - abdomen.forward * a, 1e-9 * mm);
                Vec3<Length> const abdomen_top =
                    bonePoint(abdomen, FrameOffsetMm{.right = j_chest.right - j_abdomen.right,
                                                     .forward = j_chest.forward - j_abdomen.forward,
                                                     .up = j_chest.up - j_abdomen.up});
                Vec3<Length> const chest_edge = chest.origin - chest.forward * c;
                EXPECT_QUANTITY_NEAR(dot(chest_edge - abdomen_top, abdomen.up), 0.0 * mm,
                                     1e-9 * mm);
                Vec3<Length> const chest_front_edge = chest.origin + chest.forward * c;
                EXPECT_LT(dot(chest_front_edge - abdomen_top, abdomen.up), 0.0 * mm);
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
                    if (!parent.has_value() || bendsAtTheWaist(m, i)) continue;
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
                    if (bendsAtTheWaist(m, toUnderlying(b))) continue;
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

// --- the drop and the leg rule ---

// Test inputs, not tuning values: a knee bend well inside the hip-to-ankle distance, alone and
// with every other field.
constexpr Length k_drop = 60.0 * mm;
std::array<BodyMotion, 3> const k_drop_bases = {
    BodyMotion{}, BodyMotion{.root_pitch = 0.2, .root_roll = -0.15},
    BodyMotion{.root_pitch = -0.2, .root_roll = 0.25, .torso_pitch = 0.4, .head_pitch = 0.35}};

struct LegBones {
    Bone thigh;
    Bone shin;
    Bone foot;
};
constexpr std::array<LegBones, 2> k_legs = {
    LegBones{Bone::k_left_thigh, Bone::k_left_shin, Bone::k_left_foot},
    LegBones{Bone::k_right_thigh, Bone::k_right_shin, Bone::k_right_foot}};

bool isLegBone(std::size_t i) {
    for (LegBones const& leg : k_legs) {
        if (i == toUnderlying(leg.thigh) || i == toUnderlying(leg.shin) ||
            i == toUnderlying(leg.foot)) {
            return true;
        }
    }
    return false;
}

BodyMotion dropped(BodyMotion m, Length d) {
    m.drop = d;
    return m;
}

// How far `knee` lies ahead, along `forward`, of the line from `hip` to `ankle`.
Length kneeAhead(Vec3<Length> const& hip, Vec3<Length> const& knee, Vec3<Length> const& ankle,
                 Vec3<double> const& forward) {
    Vec3<Length> const line = ankle - hip;
    Length const len = magnitude(line);
    Vec3<double> const along{(line.x / len).numerical_value_in(mp_units::one),
                             (line.y / len).numerical_value_in(mp_units::one),
                             (line.z / len).numerical_value_in(mp_units::one)};
    Vec3<Length> const rel = knee - hip;
    return dot(rel - along * dot(rel, along), forward);
}

TEST(TorsoSkeletonPoseTest, ADropKeepsTheLegSegmentLengths) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        SkeletonPose const rest = restSkeletonPose(state, k_aims[1]);
        for (BodyMotion const& base : k_drop_bases) {
            SkeletonPose const posed = torsoSkeletonPose(state, k_aims[1], dropped(base, k_drop));
            for (LegBones const& leg : k_legs) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit));
                EXPECT_QUANTITY_NEAR(
                    magnitude(bone(rest, leg.shin).origin - bone(rest, leg.thigh).origin),
                    magnitude(bone(posed, leg.shin).origin - bone(posed, leg.thigh).origin),
                    1e-6 * mm);
                EXPECT_QUANTITY_NEAR(
                    magnitude(bone(rest, leg.foot).origin - bone(rest, leg.shin).origin),
                    magnitude(bone(posed, leg.foot).origin - bone(posed, leg.shin).origin),
                    1e-6 * mm);
            }
        }
    }
}

TEST(TorsoSkeletonPoseTest, ADropBendsTheKneeAheadOfTheLineFromHipToAnkle) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            for (BodyMotion const& base : k_drop_bases) {
                SkeletonPose const posed = torsoSkeletonPose(state, aim, dropped(base, k_drop));
                Vec3<double> const forward = bone(posed, Bone::k_pelvis).forward;
                for (LegBones const& leg : k_legs) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit));
                    EXPECT_GT(kneeAhead(bone(posed, leg.thigh).origin, bone(posed, leg.shin).origin,
                                        bone(posed, leg.foot).origin, forward),
                              0.0 * mm);
                }
            }
        }
    }
}

// The feet stay planted and every bone above the legs is lowered by the drop along the root
// transform's up (the pelvis' up), axes unchanged.
TEST(TorsoSkeletonPoseTest, ADropLowersTheBodyAboveTheLegsAndLeavesTheFeet) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            for (BodyMotion const& base : k_drop_bases) {
                SkeletonPose const upright = torsoSkeletonPose(state, aim, base);
                SkeletonPose const posed = torsoSkeletonPose(state, aim, dropped(base, k_drop));
                Vec3<Length> const lowered = bone(upright, Bone::k_pelvis).up * k_drop;
                for (std::size_t i = 0; i < k_bone_count; ++i) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                    if (isLegBone(i)) continue;
                    expectVecNear(upright.bones[i].origin - lowered, posed.bones[i].origin,
                                  1e-9 * mm);
                    expectDirNear(upright.bones[i].right, posed.bones[i].right, 1e-12);
                    expectDirNear(upright.bones[i].forward, posed.bones[i].forward, 1e-12);
                    expectDirNear(upright.bones[i].up, posed.bones[i].up, 1e-12);
                }
                for (LegBones const& leg : k_legs) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " foot");
                    expectVecNear(bone(upright, leg.foot).origin, bone(posed, leg.foot).origin,
                                  1e-9 * mm);
                    expectDirNear(bone(upright, leg.foot).forward, bone(posed, leg.foot).forward,
                                  1e-12);
                    expectDirNear(bone(upright, leg.foot).up, bone(posed, leg.foot).up, 1e-12);
                }
            }
        }
    }
}

// Combined with a root pitch the feet sit at their rest places under the root transform, which
// the same motion without a drop gives.
TEST(TorsoSkeletonPoseTest, ADropWithARootPitchPlantsTheFeetWhereTheRootTransformPutsThem) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        BodyMotion const leaning{.root_pitch = k_angle};
        SkeletonPose const rest = restSkeletonPose(state, k_aims[0]);
        SkeletonPose const upright = torsoSkeletonPose(state, k_aims[0], leaning);
        SkeletonPose const posed = torsoSkeletonPose(state, k_aims[0], dropped(leaning, k_drop));
        for (LegBones const& leg : k_legs) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit));
            EXPECT_FALSE(sameFrame(bone(rest, leg.foot), bone(posed, leg.foot)));
            expectVecNear(bone(upright, leg.foot).origin, bone(posed, leg.foot).origin, 1e-9 * mm);
        }
    }
}

TEST(TorsoSkeletonPoseTest, UnderADropEveryFrameIsOrthonormalAndKeepsItsParentDistance) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            SkeletonPose const rest = restSkeletonPose(state, aim);
            for (BodyMotion const& base : k_drop_bases) {
                SkeletonPose const posed = torsoSkeletonPose(state, aim, dropped(base, k_drop));
                for (std::size_t i = 0; i < k_bone_count; ++i) {
                    BoneFrame const& f = posed.bones[i];
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                    EXPECT_NEAR(magnitude(f.right), 1.0, 1e-12);
                    EXPECT_NEAR(magnitude(f.forward), 1.0, 1e-12);
                    EXPECT_NEAR(magnitude(f.up), 1.0, 1e-12);
                    EXPECT_NEAR(dot(f.right, f.forward), 0.0, 1e-12);
                    EXPECT_NEAR(dot(f.forward, f.up), 0.0, 1e-12);
                    expectDirNear(f.up, cross(f.right, f.forward), 1e-12);
                    std::optional<Bone> const parent = boneParent(static_cast<Bone>(i));
                    if (!parent.has_value() || bendsAtTheWaist(base, i)) continue;
                    EXPECT_QUANTITY_NEAR(
                        magnitude(rest.bones[i].origin - bone(rest, *parent).origin),
                        magnitude(f.origin - bone(posed, *parent).origin), 1e-6 * mm);
                }
            }
        }
    }
}

// Boundary: a very small positive drop still gives finite frames with the knee ahead.
TEST(TorsoSkeletonPoseTest, AVerySmallDropGivesFiniteFramesWithTheKneeAhead) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        SkeletonPose const posed = torsoSkeletonPose(state, k_aims[0], {.drop = 1e-3 * mm});
        for (std::size_t i = 0; i < k_bone_count; ++i) {
            BoneFrame const& f = posed.bones[i];
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
            EXPECT_TRUE(std::isfinite(f.origin.x.numerical_value_in(mm)));
            EXPECT_TRUE(std::isfinite(f.origin.y.numerical_value_in(mm)));
            EXPECT_TRUE(std::isfinite(f.origin.z.numerical_value_in(mm)));
            EXPECT_TRUE(std::isfinite(f.forward.x) && std::isfinite(f.forward.y) &&
                        std::isfinite(f.forward.z));
            EXPECT_TRUE(std::isfinite(f.up.x) && std::isfinite(f.up.y) && std::isfinite(f.up.z));
        }
        Vec3<double> const forward = bone(posed, Bone::k_pelvis).forward;
        for (LegBones const& leg : k_legs) {
            EXPECT_GT(kneeAhead(bone(posed, leg.thigh).origin, bone(posed, leg.shin).origin,
                                bone(posed, leg.foot).origin, forward),
                      0.0 * mm)
                << suit::name(suit);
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

// --- the stride ---

// Test inputs, not tuning values: a short step and a step far beyond any leg's reach.
BodyMotion const k_short_step{
    .left_foot = {.right = -25.0 * mm, .forward = 40.0 * mm, .lift = 30.0 * mm},
    .right_foot = {.right = 25.0 * mm, .forward = -40.0 * mm, .lift = 30.0 * mm}};

BodyMotion farStep(suit::SuitType suit) {
    Length const leg = restLegLength(suit);
    return BodyMotion{
        .left_foot = {.right = leg * -0.5, .forward = leg * 2.0, .lift = leg * 0.25},
        .right_foot = {.right = leg * 0.5, .forward = leg * -2.0, .lift = leg * 0.25}};
}

// The step `m` swung through a cycle: each foot's forward by the cosine, its lift by a sine.
BodyMotion withPhase(BodyMotion m, double phase) {
    double const swing = std::cos(2.0 * std::numbers::pi * phase);
    double const rise = std::pow(std::sin(std::numbers::pi * phase), 2.0);
    for (FootStep* step : {&m.left_foot, &m.right_foot}) {
        step->forward = step->forward * swing;
        step->lift = step->lift * rise;
    }
    return m;
}

BodyMotion withoutStride(BodyMotion m) {
    m.left_foot = FootStep{};
    m.right_foot = FootStep{};
    return m;
}

BodyMotion leaningLike(BodyMotion m, BodyMotion const& base) {
    m.root_pitch = base.root_pitch;
    m.root_roll = base.root_roll;
    m.torso_pitch = base.torso_pitch;
    m.head_pitch = base.head_pitch;
    return m;
}

// The rest distances hip to knee and knee to ankle of `leg`.
std::pair<Length, Length> legSegments(PlayerState const& state, LegBones const& leg) {
    SkeletonPose const rest = restSkeletonPose(state, k_aims[0]);
    return {magnitude(bone(rest, leg.shin).origin - bone(rest, leg.thigh).origin),
            magnitude(bone(rest, leg.foot).origin - bone(rest, leg.shin).origin)};
}

// Where the documented leg rule puts `leg`'s foot under `m`, and whether its target is in reach.
std::pair<Vec3<Length>, bool> expectedFoot(PlayerState const& state, Vec3<double> const& aim,
                                           BodyMotion const& m, LegBones const& leg) {
    SkeletonPose const planted = torsoSkeletonPose(state, aim, withoutStride(m));
    BoneFrame const& t = bone(planted, Bone::k_pelvis);
    FootStep const& step = leg.foot == Bone::k_right_foot ? m.right_foot : m.left_foot;
    Vec3<Length> const target = bone(planted, leg.foot).origin + t.forward * step.forward +
                                t.right * step.right + t.up * step.lift;
    Vec3<Length> const hip = bone(planted, leg.thigh).origin;
    auto const [a, b] = legSegments(state, leg);
    Length const d = magnitude(target - hip);
    if (d <= a + b) return {target, true};
    return {hip + (target - hip) * ((a + b) / d).numerical_value_in(mp_units::one), false};
}

// Positions of `withPhase`'s made-up cycle: its ends, its quarters and either side of its middle.
constexpr std::array<double, 7> k_phases = {0.0, 0.25, 0.5 - 1e-9, 0.5, 0.625, 0.75, 1.0 - 1e-9};

TEST(TorsoSkeletonPoseStrideTest, EachFootIsOnItsDocumentedTargetOrAtFullLegTowardIt) {
    int in_reach = 0;
    int beyond = 0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (BodyMotion const& step :
             {k_short_step, dropped(k_short_step, k_drop), farStep(suit)}) {
            for (double const phase : k_phases) {
                BodyMotion const m = withPhase(step, phase);
                SkeletonPose const posed = torsoSkeletonPose(state, k_aims[1], m);
                for (LegBones const& leg : k_legs) {
                    auto const [expected, reachable] = expectedFoot(state, k_aims[1], m, leg);
                    (reachable ? in_reach : beyond) += 1;
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " phase " << phase
                                                      << " foot " << toUnderlying(leg.foot));
                    expectVecNear(expected, bone(posed, leg.foot).origin, 1e-6 * mm);
                }
            }
        }
    }
    EXPECT_GT(in_reach, 0);
    EXPECT_GT(beyond, 0);
}

// A stride with a drop and with every root and torso field: the leg segments keep their rest
// lengths and every frame is finite, orthonormal and right-handed.
TEST(TorsoSkeletonPoseStrideTest, AStrideWithADropAndALeanKeepsTheSegmentsAndFrames) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (BodyMotion const& base : k_drop_bases) {
            for (BodyMotion const& step : {k_short_step, farStep(suit)}) {
                for (double const phase : k_phases) {
                    for (Length const d : {Length{}, k_drop}) {
                        BodyMotion const m = dropped(leaningLike(withPhase(step, phase), base), d);
                        SkeletonPose const posed = torsoSkeletonPose(state, k_aims[2], m);
                        SCOPED_TRACE(::testing::Message() << suit::name(suit) << " phase " << phase
                                                          << " drop " << d.numerical_value_in(mm));
                        for (BoneFrame const& f : posed.bones) {
                            ASSERT_TRUE(std::isfinite(f.origin.x.numerical_value_in(mm)) &&
                                        std::isfinite(f.origin.y.numerical_value_in(mm)) &&
                                        std::isfinite(f.origin.z.numerical_value_in(mm)));
                            EXPECT_NEAR(magnitude(f.right), 1.0, 1e-12);
                            EXPECT_NEAR(magnitude(f.forward), 1.0, 1e-12);
                            EXPECT_NEAR(dot(f.right, f.forward), 0.0, 1e-12);
                            EXPECT_NEAR(dot(f.forward, f.up), 0.0, 1e-12);
                            expectDirNear(f.up, cross(f.right, f.forward), 1e-12);
                        }
                        for (LegBones const& leg : k_legs) {
                            auto const [a, b] = legSegments(state, leg);
                            EXPECT_QUANTITY_NEAR(a,
                                                 magnitude(bone(posed, leg.shin).origin -
                                                           bone(posed, leg.thigh).origin),
                                                 1e-6 * mm);
                            EXPECT_QUANTITY_NEAR(b,
                                                 magnitude(bone(posed, leg.foot).origin -
                                                           bone(posed, leg.shin).origin),
                                                 1e-6 * mm);
                        }
                    }
                }
            }
        }
    }
}

// for a bent leg, the rest hinge carried by thigh and shin (from the rest
// pelvis' axes) is one world hinge, perpendicular to both posed segments and equal to the posed
// joints' bend normal. Returns whether the leg was bent clearly enough to check.
bool expectSharedLegHinge(SkeletonPose const& rest, SkeletonPose const& posed,
                          LegBones const& leg) {
    BoneFrame const& rest_root = bone(rest, Bone::k_pelvis);
    Vec3<double> const n0 =
        normalized(cross(normalized(bone(rest, leg.shin).origin - bone(rest, leg.thigh).origin),
                         normalized(bone(rest, leg.foot).origin - bone(rest, leg.shin).origin)));
    Vec3<double> const d_a =
        normalized(bone(posed, leg.shin).origin - bone(posed, leg.thigh).origin);
    Vec3<double> const d_b =
        normalized(bone(posed, leg.foot).origin - bone(posed, leg.shin).origin);
    // `n0` read along the rest root's axes, rebuilt on `onto`'s.
    auto const carried = [&](BoneFrame const& onto) {
        return onto.right * dot(n0, rest_root.right) + onto.forward * dot(n0, rest_root.forward) +
               onto.up * dot(n0, rest_root.up);
    };
    if (magnitude(cross(d_a, d_b)) < 2.0 * k_limb_straight_sine) return false;
    Vec3<double> const n = carried(bone(posed, leg.thigh));
    expectDirNear(n, carried(bone(posed, leg.shin)), 1e-9);
    EXPECT_NEAR(dot(n, d_a), 0.0, 1e-9);
    EXPECT_NEAR(dot(n, d_b), 0.0, 1e-9);
    // The hinge is the posed joints' own bend normal, and a rest axis on the positive side
    // of the rest bend plane stays on the positive side of the posed one.
    Vec3<double> const bend_normal = cross(d_a, d_b);
    expectDirNear(normalized(bend_normal), n, 1e-9);
    for (Bone const b : {leg.thigh, leg.shin}) {
        BoneFrame const& f = bone(posed, b);
        for (auto const& [rest_axis, posed_axis] :
             {std::pair{rest_root.right, f.right}, std::pair{rest_root.forward, f.forward},
              std::pair{rest_root.up, f.up}}) {
            double const rest_side = dot(rest_axis, n0);
            if (std::abs(rest_side) < 0.1) continue;
            EXPECT_GT(dot(posed_axis, bend_normal) * rest_side, 0.0) << "bone " << toUnderlying(b);
        }
    }
    return true;
}

TEST(TorsoSkeletonPoseStrideTest, BothBonesOfABentLegShareOneHingeUnderADropAStrideAndBoth) {
    int bent = 0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            SkeletonPose const rest = restSkeletonPose(state, aim);
            for (BodyMotion const& base : k_drop_bases) {
                std::vector<BodyMotion> motions = {dropped(base, k_drop)};
                for (BodyMotion const& step : {k_short_step, farStep(suit)}) {
                    for (double const phase : k_phases) {
                        BodyMotion const striding = leaningLike(withPhase(step, phase), base);
                        motions.push_back(striding);
                        motions.push_back(dropped(striding, k_drop));
                    }
                }
                for (BodyMotion const& m : motions) {
                    SkeletonPose const posed = torsoSkeletonPose(state, aim, m);
                    for (LegBones const& leg : k_legs) {
                        SCOPED_TRACE(::testing::Message() << suit::name(suit) << " drop "
                                                          << m.drop.numerical_value_in(mm)
                                                          << " foot " << toUnderlying(leg.foot));
                        if (expectSharedLegHinge(rest, posed, leg)) ++bent;
                    }
                }
            }
        }
    }
    EXPECT_GT(bent, 0);
}

TEST(TorsoSkeletonPoseStrideTest, ALegWithoutDropOrStrideHasTheRootsAxesExactly) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (BodyMotion const& base : k_drop_bases) {
            SkeletonPose const posed = torsoSkeletonPose(state, k_aims[1], withoutStride(base));
            for (LegBones const& leg : k_legs) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit));
                expectSameAxes(bone(posed, Bone::k_pelvis), bone(posed, leg.thigh));
                expectSameAxes(bone(posed, Bone::k_pelvis), bone(posed, leg.shin));
            }
        }
    }
}

// A stride moves only the leg bones: every other bone is what it is without the stride.
TEST(TorsoSkeletonPoseStrideTest, AStrideMovesOnlyTheLegs) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (BodyMotion const& base : k_drop_bases) {
            BodyMotion const m = leaningLike(k_short_step, base);
            SkeletonPose const still = torsoSkeletonPose(state, k_aims[1], withoutStride(m));
            SkeletonPose const posed = torsoSkeletonPose(state, k_aims[1], m);
            for (std::size_t i = 0; i < k_bone_count; ++i) {
                if (isLegBone(i)) continue;
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                expectSameFrame(still.bones[i], posed.bones[i]);
            }
        }
    }
}

// A step on one foot leaves the other leg, and every bone above the legs, where it is.
TEST(TorsoSkeletonPoseStrideTest, AStepOnOneFootMovesOnlyThatSidesLeg) {
    FootStep const step{.right = 30.0 * mm, .forward = 80.0 * mm, .lift = 40.0 * mm};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        SkeletonPose const rest = torsoSkeletonPose(state, k_aims[1], BodyMotion{});
        SkeletonPose const left = torsoSkeletonPose(state, k_aims[1], {.left_foot = step});
        SkeletonPose const right = torsoSkeletonPose(state, k_aims[1], {.right_foot = step});
        for (std::size_t i = 0; i < k_bone_count; ++i) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
            bool const left_leg = i == toUnderlying(Bone::k_left_thigh) ||
                                  i == toUnderlying(Bone::k_left_shin) ||
                                  i == toUnderlying(Bone::k_left_foot);
            bool const right_leg = i == toUnderlying(Bone::k_right_thigh) ||
                                   i == toUnderlying(Bone::k_right_shin) ||
                                   i == toUnderlying(Bone::k_right_foot);
            if (!left_leg) expectSameFrame(rest.bones[i], left.bones[i]);
            if (!right_leg) expectSameFrame(rest.bones[i], right.bones[i]);
        }
        EXPECT_FALSE(sameFrame(bone(rest, Bone::k_left_foot), bone(left, Bone::k_left_foot)));
        EXPECT_FALSE(sameFrame(bone(rest, Bone::k_right_foot), bone(right, Bone::k_right_foot)));
    }
}

// A step's pitch only turns that foot's axes: no origin moves and no leg is re-posed.
TEST(TorsoSkeletonPoseStrideTest, AStepsPitchTurnsOnlyThatFoot) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        SkeletonPose const rest = torsoSkeletonPose(state, k_aims[1], BodyMotion{});
        SkeletonPose const posed =
            torsoSkeletonPose(state, k_aims[1], {.right_foot = {.pitch = 0.5}});
        for (std::size_t i = 0; i < k_bone_count; ++i) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
            if (i == toUnderlying(Bone::k_right_foot)) {
                expectVecEq(rest.bones[i].origin, posed.bones[i].origin);
                EXPECT_LT(dot(posed.bones[i].forward, bone(rest, Bone::k_pelvis).up), 0.0);
            } else {
                expectSameFrame(rest.bones[i], posed.bones[i]);
            }
        }
    }
}

TEST(RestLegLengthTest, IsTheRestDistanceFromHipToAnkle) {
    for (suit::SuitType const suit : k_suits) {
        SkeletonPose const rest = restSkeletonPose(standing(suit), k_aims[0]);
        for (LegBones const& leg : k_legs) {
            EXPECT_QUANTITY_NEAR(
                restLegLength(suit),
                magnitude(bone(rest, leg.foot).origin - bone(rest, leg.thigh).origin), 1e-9 * mm)
                << suit::name(suit);
        }
    }
}

// --- the level-feet rule (feet_level) and levelStanceDrop ---

// Test leans (radians): forward, backward, left, right and one diagonal. Inputs, not tuning.
std::array<BodyMotion, 5> const k_leans = {
    BodyMotion{.root_pitch = 0.12}, BodyMotion{.root_pitch = -0.12}, BodyMotion{.root_roll = -0.12},
    BodyMotion{.root_roll = 0.12}, BodyMotion{.root_pitch = 0.09, .root_roll = -0.08}};

BodyMotion leveled(BodyMotion m, double feet_level) {
    m.feet_level = feet_level;
    return m;
}

FootStep const& stepOf(BodyMotion const& m, LegBones const& leg) {
    return leg.foot == Bone::k_right_foot ? m.right_foot : m.left_foot;
}

// The documented level target of `leg` under `m` (feet_level 1 with a root lean): the foot's rest
// place under the root transform at its rest height, plus the step along the rest pelvis axes.
Vec3<Length> levelTarget(PlayerState const& state, Vec3<double> const& aim, BodyMotion const& m,
                         LegBones const& leg) {
    SkeletonPose const rest = restSkeletonPose(state, aim);
    BodyMotion const lean_only{.root_pitch = m.root_pitch, .root_roll = m.root_roll};
    Vec3<Length> const a = bone(torsoSkeletonPose(state, aim, lean_only), leg.foot).origin;
    BoneFrame const& f = bone(rest, Bone::k_pelvis);
    FootStep const& step = stepOf(m, leg);
    return Vec3<Length>{a.x, a.y, bone(rest, leg.foot).origin.z} + f.forward * step.forward +
           f.right * step.right + f.up * (step.lift + m.foot_lift);
}

void expectOrthonormalRightHanded(BoneFrame const& f) {
    EXPECT_NEAR(magnitude(f.right), 1.0, 1e-12);
    EXPECT_NEAR(magnitude(f.forward), 1.0, 1e-12);
    EXPECT_NEAR(magnitude(f.up), 1.0, 1e-12);
    EXPECT_NEAR(dot(f.right, f.forward), 0.0, 1e-12);
    EXPECT_NEAR(dot(f.forward, f.up), 0.0, 1e-12);
    expectDirNear(f.up, cross(f.right, f.forward), 1e-12);
}

// Steps through the documented cases: none, a stance and a swing stride, and sideways steps.
std::array<BodyMotion, 4> const k_level_steps = {
    BodyMotion{}, k_short_step, withPhase(k_short_step, 0.0),
    BodyMotion{.left_foot = {.right = -60.0 * mm}, .right_foot = {.right = 45.0 * mm}}};

TEST(TorsoSkeletonPoseLevelFeetTest, WithoutALeanFeetLevelChangesNoBone) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (BodyMotion const& base :
             {BodyMotion{}, BodyMotion{.torso_pitch = 0.3, .head_pitch = -0.2},
              dropped(k_short_step, k_drop), BodyMotion{.foot_pitch = 0.1, .foot_roll = -0.1}}) {
            SkeletonPose const plain = torsoSkeletonPose(state, k_aims[1], base);
            SkeletonPose const level = torsoSkeletonPose(state, k_aims[1], leveled(base, 1.0));
            for (std::size_t i = 0; i < plain.bones.size(); ++i) {
                EXPECT_TRUE(sameFrame(plain.bones[i], level.bones[i]))
                    << suit::name(suit) << " bone " << i;
            }
        }
    }
}

// feet_level 0 under a lean is the swung rule: each foot within reach is on the documented swung
// target (the stride tests' expectation), whatever the lean.
TEST(TorsoSkeletonPoseLevelFeetTest, FeetLevelZeroUnderALeanSwingsTheLegsWithTheBody) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (BodyMotion const& lean : k_leans) {
            BodyMotion const m = leveled(leaningLike(k_short_step, lean), 0.0);
            SkeletonPose const posed = torsoSkeletonPose(state, k_aims[0], m);
            for (LegBones const& leg : k_legs) {
                auto const [expected, reachable] = expectedFoot(state, k_aims[0], m, leg);
                if (!reachable) continue;
                expectVecNear(expected, bone(posed, leg.foot).origin, 1e-6 * mm);
            }
        }
    }
}

TEST(TorsoSkeletonPoseLevelFeetTest, LeaningWithoutStepsTheFeetStandLevelAtTheirRestHeight) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            SkeletonPose const rest = restSkeletonPose(state, aim);
            for (BodyMotion const& lean : k_leans) {
                BodyMotion m = leveled(lean, 1.0);
                m.drop = levelStanceDrop(state, aim, m);
                SkeletonPose const posed = torsoSkeletonPose(state, aim, m);
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pitch "
                                                  << lean.root_pitch << " roll " << lean.root_roll);
                for (LegBones const& leg : k_legs) {
                    BoneFrame const& foot = bone(posed, leg.foot);
                    EXPECT_QUANTITY_NEAR(bone(rest, leg.foot).origin.z, foot.origin.z, 1e-6 * mm);
                    expectVecNear(levelTarget(state, aim, m, leg), foot.origin, 1e-6 * mm);
                    expectSameAxes(bone(rest, Bone::k_pelvis), foot);
                    auto const [a, b] = legSegments(state, leg);
                    EXPECT_QUANTITY_NEAR(
                        a, magnitude(bone(posed, leg.shin).origin - bone(posed, leg.thigh).origin),
                        1e-6 * mm);
                    EXPECT_QUANTITY_NEAR(b, magnitude(foot.origin - bone(posed, leg.shin).origin),
                                         1e-6 * mm);
                }
            }
        }
    }
}

TEST(TorsoSkeletonPoseLevelFeetTest, WithStepsEachFootIsOnItsLevelTarget) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (BodyMotion const& lean : k_leans) {
            for (BodyMotion const& steps : k_level_steps) {
                BodyMotion m = leveled(leaningLike(steps, lean), 1.0);
                m.drop = levelStanceDrop(state, k_aims[1], m);
                SkeletonPose const posed = torsoSkeletonPose(state, k_aims[1], m);
                for (LegBones const& leg : k_legs) {
                    SCOPED_TRACE(::testing::Message()
                                 << suit::name(suit) << " pitch " << lean.root_pitch << " roll "
                                 << lean.root_roll << " foot " << toUnderlying(leg.foot));
                    expectVecNear(levelTarget(state, k_aims[1], m, leg),
                                  bone(posed, leg.foot).origin, 1e-6 * mm);
                }
            }
        }
    }
}

// Between 0 and 1 each ankle target lies on the segment between the swung and the levelled
// targets, at the share feet_level; every frame stays orthonormal and right-handed.
TEST(TorsoSkeletonPoseLevelFeetTest, APartLevelFootLiesBetweenTheTwoRulesTargets) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (BodyMotion const& lean : k_leans) {
            for (BodyMotion const& steps : k_level_steps) {
                BodyMotion const base = leaningLike(steps, lean);
                for (double const share : {0.25, 0.5, 0.8}) {
                    Length const drop =
                        std::max({levelStanceDrop(state, k_aims[2], leveled(base, 0.0)),
                                  levelStanceDrop(state, k_aims[2], leveled(base, 1.0)),
                                  levelStanceDrop(state, k_aims[2], leveled(base, share))});
                    SkeletonPose const swung =
                        torsoSkeletonPose(state, k_aims[2], dropped(leveled(base, 0.0), drop));
                    SkeletonPose const level =
                        torsoSkeletonPose(state, k_aims[2], dropped(leveled(base, 1.0), drop));
                    SkeletonPose const part =
                        torsoSkeletonPose(state, k_aims[2], dropped(leveled(base, share), drop));
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " share " << share);
                    for (LegBones const& leg : k_legs) {
                        Vec3<Length> const s = bone(swung, leg.foot).origin;
                        Vec3<Length> const l = bone(level, leg.foot).origin;
                        expectVecNear(s + (l - s) * share, bone(part, leg.foot).origin, 1e-6 * mm);
                    }
                    for (BoneFrame const& f : part.bones) expectOrthonormalRightHanded(f);
                }
            }
        }
    }
}

TEST(LevelStanceDropTest, IsZeroForTheZeroMotion) {
    for (suit::SuitType const suit : k_suits) {
        for (Vec3<double> const& aim : k_aims) {
            EXPECT_QUANTITY_EQ(0.0 * mm, levelStanceDrop(standing(suit), aim, BodyMotion{}));
        }
    }
}

// How far (mm) the worse foot of `m` (feet_level 1, leaning) is from its level target.
double worstFootMissMm(PlayerState const& state, Vec3<double> const& aim, BodyMotion const& m) {
    SkeletonPose const posed = torsoSkeletonPose(state, aim, m);
    double worst = 0.0;
    for (LegBones const& leg : k_legs) {
        Vec3<Length> const target = levelTarget(state, aim, m, leg);
        worst = std::max(worst,
                         magnitude(target - bone(posed, leg.foot).origin).numerical_value_in(mm));
    }
    return worst;
}

// Over suits, leans, steps on the sweep disc and lifts: with the returned drop each foot is on
// its target; with 2 mm less (when the drop is above 2 mm) one is not.
TEST(LevelStanceDropTest, IsTheSmallestDropThatPutsBothFeetOnTheirTargets) {
    int tight = 0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        Length const radius = legSweepRadius(suit);
        Length const cap = restLegLength(suit) * k_level_stance_drop_cap_share;
        for (BodyMotion const& lean : k_leans) {
            for (int k = 0; k < 8; ++k) {
                double const a = k * std::numbers::pi / 4.0;
                for (double const reach : {0.5, 1.0}) {
                    for (Length const lift : {Length{}, radius * 0.3}) {
                        BodyMotion m = leveled(lean, 1.0);
                        m.left_foot = {.right = radius * reach * std::sin(a),
                                       .forward = radius * reach * std::cos(a),
                                       .lift = lift};
                        m.right_foot = {.right = radius * reach * -std::sin(a),
                                        .forward = radius * reach * -std::cos(a)};
                        Length const drop = levelStanceDrop(state, k_aims[0], m);
                        SCOPED_TRACE(::testing::Message()
                                     << suit::name(suit) << " pitch " << lean.root_pitch << " roll "
                                     << lean.root_roll << " dir " << k << " reach " << reach
                                     << " drop " << drop.numerical_value_in(mm));
                        ASSERT_LT(drop, cap);
                        EXPECT_LE(worstFootMissMm(state, k_aims[0], dropped(m, drop)), 1e-6);
                        if (drop > 2.0 * mm) {
                            ++tight;
                            EXPECT_GT(
                                worstFootMissMm(state, k_aims[0], dropped(m, drop - 2.0 * mm)),
                                1e-6);
                        }
                    }
                }
            }
        }
    }
    EXPECT_GT(tight, 0);
}

TEST(LevelStanceDropTest, NeverExceedsTheCapAndIsTheCapForATargetOutOfReach) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        Length const cap = restLegLength(suit) * k_level_stance_drop_cap_share;
        for (BodyMotion const& lean : k_leans) {
            BodyMotion const far = leveled(leaningLike(farStep(suit), lean), 1.0);
            EXPECT_LE(levelStanceDrop(state, k_aims[0], far), cap) << suit::name(suit);
            BodyMotion beyond = leveled(lean, 1.0);
            beyond.left_foot.forward = restLegLength(suit) * 3.0;
            EXPECT_QUANTITY_EQ(cap, levelStanceDrop(state, k_aims[0], beyond)) << suit::name(suit);
        }
    }
}

TEST(LevelStanceDropTest, IgnoresTheTorsoTheHeadTheFootAnglesTheBoardRollAndTheDrop) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (BodyMotion const& lean : k_leans) {
            BodyMotion const m = leveled(leaningLike(k_short_step, lean), 1.0);
            Length const reference = levelStanceDrop(state, k_aims[1], m);
            BodyMotion other = m;
            other.torso_pitch = 0.4;
            other.head_pitch = -0.3;
            other.foot_pitch = 0.2;
            other.foot_roll = -0.15;
            other.board_roll = 0.25;
            other.drop = 70.0 * mm;
            EXPECT_QUANTITY_EQ(reference, levelStanceDrop(state, k_aims[1], other))
                << suit::name(suit);
        }
    }
}

// --- the neck pitch and the hip shift ---

// The rest offset from `from`'s joint to `to`'s joint, as a body-frame offset.
FrameOffsetMm jointOffset(suit::SuitType suit, Bone from, Bone to) {
    FrameOffsetMm const a = suitSkeleton(suit).joint[toUnderlying(from)];
    FrameOffsetMm const b = suitSkeleton(suit).joint[toUnderlying(to)];
    return FrameOffsetMm{
        .right = b.right - a.right, .forward = b.forward - a.forward, .up = b.up - a.up};
}

BodyMotion withNeck(BodyMotion m, double neck) {
    m.neck_pitch = neck;
    return m;
}

BodyMotion withHip(BodyMotion m, double hip) {
    m.hip_back = hip;
    return m;
}

std::array<BodyMotion, 3> const k_neck_bases = {
    BodyMotion{.head_pitch = 0.3}, BodyMotion{.torso_pitch = 0.3, .head_pitch = -0.4},
    BodyMotion{.root_pitch = -0.2, .root_roll = 0.25, .torso_pitch = 0.4, .head_pitch = 0.35}};

TEST(TorsoSkeletonPoseNeckTest, NeckPitchTurnsTheNeckAxesAndCarriesTheHeadOriginOnly) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            for (BodyMotion const& base : k_neck_bases) {
                SkeletonPose const plain = torsoSkeletonPose(state, aim, base);
                for (double const neck : {-0.6, -0.2, 0.2}) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " neck " << neck);
                    SkeletonPose const posed = torsoSkeletonPose(state, aim, withNeck(base, neck));
                    for (std::size_t i = 0; i < k_bone_count; ++i) {
                        if (i == toUnderlying(Bone::k_neck) || i == toUnderlying(Bone::k_head)) {
                            continue;
                        }
                        EXPECT_TRUE(sameFrame(plain.bones[i], posed.bones[i])) << "bone " << i;
                    }
                    BoneFrame const& chest = bone(posed, Bone::k_chest);
                    BoneFrame const& neck_bone = bone(posed, Bone::k_neck);
                    expectVecEq(bone(plain, Bone::k_neck).origin, neck_bone.origin);
                    double const c = std::cos(neck);
                    double const s = std::sin(neck);
                    expectDirNear(chest.right, neck_bone.right, 1e-12);
                    expectDirNear(chest.forward * c + chest.up * s, neck_bone.forward, 1e-12);
                    expectDirNear(chest.up * c - chest.forward * s, neck_bone.up, 1e-12);
                    EXPECT_TRUE(sameAxes(bone(plain, Bone::k_head), bone(posed, Bone::k_head)));
                    expectVecNear(
                        bonePoint(neck_bone, jointOffset(suit, Bone::k_neck, Bone::k_head)),
                        bone(posed, Bone::k_head).origin, 1e-9 * mm);
                }
            }
        }
    }
}

TEST(TorsoSkeletonPoseNeckTest, ADownwardNeckMovesTheHeadForwardAndDown) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            SkeletonPose const rest = restSkeletonPose(state, aim);
            for (double const neck : {-0.6, -0.2}) {
                SkeletonPose const posed =
                    torsoSkeletonPose(state, aim, BodyMotion{.neck_pitch = neck});
                Vec3<Length> const moved =
                    bone(posed, Bone::k_head).origin - bone(rest, Bone::k_head).origin;
                EXPECT_GT(dot(moved, bone(rest, Bone::k_pelvis).forward), 0.0 * mm)
                    << suit::name(suit) << " " << neck;
                EXPECT_LT(moved.z, 0.0 * mm) << suit::name(suit) << " " << neck;
            }
        }
    }
}

constexpr std::array<Bone, 11> k_upper_bones = {
    Bone::k_pelvis,        Bone::k_abdomen,   Bone::k_chest,
    Bone::k_neck,          Bone::k_head,      Bone::k_left_upper_arm,
    Bone::k_left_forearm,  Bone::k_left_hand, Bone::k_right_upper_arm,
    Bone::k_right_forearm, Bone::k_right_hand};

std::array<BodyMotion, 3> const k_hip_bases = {
    BodyMotion{}, BodyMotion{.torso_pitch = 0.3, .head_pitch = -0.4},
    BodyMotion{.torso_pitch = -0.1, .head_pitch = 0.5, .neck_pitch = -0.3}};

// The vector the hip shift and drop rule moves every bone above the legs by, without root motion.
Vec3<Length> hipShift(SkeletonPose const& rest, LookOffset const& o, Length drop) {
    BoneFrame const& pelvis = rest.bones[toUnderlying(Bone::k_pelvis)];
    Length const d = std::max(drop, -o.up);
    return pelvis.forward * o.forward - pelvis.up * d;
}

TEST(TorsoSkeletonPoseHipTest, TheHipShiftPlantsTheFeetKeepsTheLegsAndMovesTheBodyBackAndDown) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            SkeletonPose const rest = restSkeletonPose(state, aim);
            Vec3<double> const forward = bone(rest, Bone::k_pelvis).forward;
            for (BodyMotion const& base : k_hip_bases) {
                SkeletonPose const plain = torsoSkeletonPose(state, aim, base);
                for (double const hip : {0.05, 0.19, 0.3}) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " hip " << hip);
                    SkeletonPose const posed = torsoSkeletonPose(state, aim, withHip(base, hip));
                    for (LegBones const& leg : k_legs) {
                        expectVecEq(bone(rest, leg.foot).origin, bone(posed, leg.foot).origin);
                        EXPECT_QUANTITY_NEAR(
                            magnitude(bone(rest, leg.shin).origin - bone(rest, leg.thigh).origin),
                            magnitude(bone(posed, leg.shin).origin - bone(posed, leg.thigh).origin),
                            1e-6 * mm);
                        EXPECT_QUANTITY_NEAR(
                            magnitude(bone(rest, leg.foot).origin - bone(rest, leg.shin).origin),
                            magnitude(bone(posed, leg.foot).origin - bone(posed, leg.shin).origin),
                            1e-6 * mm);
                    }
                    Vec3<Length> const common =
                        bone(posed, Bone::k_pelvis).origin - bone(plain, Bone::k_pelvis).origin;
                    EXPECT_LT(dot(common, forward), 0.0 * mm);
                    EXPECT_LE(common.z, 0.0 * mm);
                    expectVecNear(hipShift(rest, lookHipOffset(suit, hip), 0.0 * mm), common,
                                  1e-6 * mm);
                    for (Bone const b : k_upper_bones) {
                        expectVecNear(bone(plain, b).origin + common, bone(posed, b).origin,
                                      1e-6 * mm);
                    }
                }
            }
        }
    }
}

// d = max(drop, -o.up): a drop smaller than the hip's own drop is absorbed, a larger one wins.
TEST(TorsoSkeletonPoseHipTest, TheBodyDropsByTheLargerOfTheDropAndTheHipsDrop) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        SkeletonPose const rest = restSkeletonPose(state, k_aims[1]);
        for (double const hip : {0.05, 0.19, 0.3}) {
            LookOffset const o = lookHipOffset(suit, hip);
            Length const hip_drop = -o.up;
            for (Length const drop : std::array<Length, 2>{hip_drop * 0.5, hip_drop + 40.0 * mm}) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " hip " << hip);
                SkeletonPose const posed =
                    torsoSkeletonPose(state, k_aims[1], BodyMotion{.hip_back = hip, .drop = drop});
                expectVecNear(bone(rest, Bone::k_pelvis).origin + hipShift(rest, o, drop),
                              bone(posed, Bone::k_pelvis).origin, 1e-6 * mm);
                expectVecNear(bone(rest, Bone::k_head).origin + hipShift(rest, o, drop),
                              bone(posed, Bone::k_head).origin, 1e-6 * mm);
                for (LegBones const& leg : k_legs) {
                    expectVecNear(bone(rest, leg.foot).origin, bone(posed, leg.foot).origin,
                                  1e-6 * mm);
                }
            }
        }
    }
}

TEST(TorsoSkeletonPoseHipTest, ZeroNeckAndHipSpelledOutChangeNoBone) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            for (BodyMotion const& m : k_motions) {
                SkeletonPose const a = torsoSkeletonPose(state, aim, m);
                SkeletonPose const b =
                    torsoSkeletonPose(state, aim, withHip(withNeck(m, 0.0), 0.0));
                for (std::size_t i = 0; i < k_bone_count; ++i) {
                    EXPECT_TRUE(sameFrame(a.bones[i], b.bones[i])) << suit::name(suit) << " " << i;
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
