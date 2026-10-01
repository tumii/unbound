// PLAN-movable-rig: animation/body_motion.hpp's torsoSkeletonPose, against its documented
// exactness, directions, rigidity and covariance. A non-finite field is undefined and not tested.
#include "src/unbound/animation/body_motion.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <utility>

#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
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

// PLAN-body-motion fix round 1 (orchestrator decisions D18, D19): the torso bends at the waist.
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
                Length const a = MilliMeterF64{p.abdomen_half.forward} * s;
                Length const c = MilliMeterF64{p.chest_half.forward} * s;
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

// --- the drop and the leg rule (PLAN-body-motion) ---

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

// --- the stride (PLAN-stride-and-surface-lean) ---

// Test inputs, not tuning values: a short step and a step far beyond any leg's reach.
BodyMotion const k_short_step{
    .stride_forward = 40.0 * mm, .stride_right = -25.0 * mm, .stride_lift = 30.0 * mm};

BodyMotion farStep(suit::SuitType suit) {
    return BodyMotion{.stride_forward = restLegLength(suit) * 2.0,
                      .stride_right = restLegLength(suit) * 0.5,
                      .stride_lift = restLegLength(suit) * 0.25};
}

BodyMotion withPhase(BodyMotion m, double phase) {
    m.stride_phase = phase;
    return m;
}

BodyMotion withoutStride(BodyMotion m) {
    m.stride_phase = 0.0;
    m.stride_forward = Length{};
    m.stride_right = Length{};
    m.stride_lift = Length{};
    return m;
}

BodyMotion leaningLike(BodyMotion m, BodyMotion const& base) {
    m.root_pitch = base.root_pitch;
    m.root_roll = base.root_roll;
    m.torso_pitch = base.torso_pitch;
    m.head_pitch = base.head_pitch;
    return m;
}

// The documented cycle of a foot at cycle position `u`: the weight `w` and the lift's share of
// `stride_lift`.
struct CyclePoint {
    double w;
    double lift_share;
};

CyclePoint cycleAt(double u) {
    if (u < 0.5) return {.w = 1.0 - 4.0 * u, .lift_share = 0.0};
    return {.w = 4.0 * u - 3.0, .lift_share = std::sin(2.0 * std::numbers::pi * (u - 0.5))};
}

double cycleOf(Bone foot, double phase) {
    if (foot == Bone::k_right_foot) return phase;
    double const u = phase + 0.5;
    return u >= 1.0 ? u - 1.0 : u;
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
    CyclePoint const c = cycleAt(cycleOf(leg.foot, m.stride_phase));
    double const side = leg.foot == Bone::k_right_foot ? 1.0 : -1.0;
    Vec3<Length> const target = bone(planted, leg.foot).origin +
                                t.forward * (m.stride_forward * c.w) +
                                t.right * (m.stride_right * c.w + abs(m.stride_right) * side) +
                                t.up * (m.stride_lift * c.lift_share);
    Vec3<Length> const hip = bone(planted, leg.thigh).origin;
    auto const [a, b] = legSegments(state, leg);
    Length const d = magnitude(target - hip);
    if (d <= a + b) return {target, true};
    return {hip + (target - hip) * ((a + b) / d).numerical_value_in(mp_units::one), false};
}

Vec3<Length> footOffset(PlayerState const& state, Vec3<double> const& aim, BodyMotion const& m,
                        Bone foot) {
    return bone(torsoSkeletonPose(state, aim, m), foot).origin -
           bone(torsoSkeletonPose(state, aim, withoutStride(m)), foot).origin;
}

// The classes of the cycle position: start of stance, mid stance, either side of the stance-to-
// swing boundary, mid swing, just below 1.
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

TEST(TorsoSkeletonPoseStrideTest, TheFootIsContinuousAcrossBothCycleBoundaries) {
    constexpr double k_eps = 1e-9;
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (BodyMotion const& step : {k_short_step, farStep(suit)}) {
            Length const tol =
                (abs(step.stride_forward) + abs(step.stride_right) + step.stride_lift) *
                    (8.0 * k_eps) +
                1e-6 * mm;
            for (auto const [below, at] :
                 {std::pair{0.5 - k_eps, 0.5}, std::pair{1.0 - k_eps, 0.0}}) {
                for (LegBones const& leg : k_legs) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " at " << at
                                                      << " foot " << toUnderlying(leg.foot));
                    expectVecNear(
                        bone(torsoSkeletonPose(state, k_aims[0], withPhase(step, below)), leg.foot)
                            .origin,
                        bone(torsoSkeletonPose(state, k_aims[0], withPhase(step, at)), leg.foot)
                            .origin,
                        tol);
                }
            }
        }
    }
}

// The left foot at phase `p` is where the right foot is at phase `p + 1/2`, each from its own
// rest place, apart from the side step's outward shift of `|stride_right|` each foot takes to its
// own side.
TEST(TorsoSkeletonPoseStrideTest, TheTwoFeetAreHalfACycleApart) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        Vec3<double> const right =
            bone(torsoSkeletonPose(state, k_aims[0], BodyMotion{}), Bone::k_pelvis).right;
        Vec3<Length> const outward = right * abs(k_short_step.stride_right);
        // With a drop every target of the short step is within reach, so the feet are on them.
        BodyMotion const step = dropped(k_short_step, k_drop);
        for (int k = 0; k < 8; ++k) {
            double const phase = k / 16.0;
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " phase " << phase);
            expectVecNear(
                footOffset(state, k_aims[0], withPhase(step, phase), Bone::k_left_foot) + outward,
                footOffset(state, k_aims[0], withPhase(step, phase + 0.5), Bone::k_right_foot) -
                    outward,
                1e-6 * mm);
        }
    }
}

// Within reach a foot does not rise in its stance and rises inside its swing.
TEST(TorsoSkeletonPoseStrideTest, AFootLiftsOnlyInItsSwing) {
    BodyMotion const lift_only{.stride_lift = 30.0 * mm};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        Vec3<double> const up = bone(restSkeletonPose(state, k_aims[0]), Bone::k_pelvis).up;
        for (int k = 0; k < 32; ++k) {
            double const phase = k / 32.0;
            Length const rise = dot(
                footOffset(state, k_aims[0], withPhase(lift_only, phase), Bone::k_right_foot), up);
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " phase " << phase);
            if (phase <= 0.5) {
                EXPECT_QUANTITY_NEAR(rise, 0.0 * mm, 1e-6 * mm);
            } else {
                EXPECT_GT(rise, 0.0 * mm);
            }
        }
    }
}

// During stance a foot within reach moves in the body's frame by -(forward * stride_forward +
// right * stride_right) * 4 per unit of phase.
TEST(TorsoSkeletonPoseStrideTest, DuringStanceAFootInReachMovesBackAtTheDocumentedRate) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            BoneFrame const t = bone(restSkeletonPose(state, aim), Bone::k_pelvis);
            Vec3<Length> const per_phase =
                (t.forward * k_short_step.stride_forward + t.right * k_short_step.stride_right) *
                -4.0;
            for (auto const [u0, u1] : {std::pair{0.0, 0.25}, std::pair{0.1, 0.45}}) {
                // The drop bends the knee, so the short step is within the leg's reach.
                BodyMotion const m0 = dropped(withPhase(k_short_step, u0), k_drop);
                BodyMotion const m1 = dropped(withPhase(k_short_step, u1), k_drop);
                ASSERT_TRUE(expectedFoot(state, aim, m0, k_legs[1]).second);
                ASSERT_TRUE(expectedFoot(state, aim, m1, k_legs[1]).second);
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " " << u0 << " to " << u1);
                expectVecNear(per_phase * (u1 - u0),
                              footOffset(state, aim, m1, Bone::k_right_foot) -
                                  footOffset(state, aim, m0, Bone::k_right_foot),
                              1e-6 * mm);
            }
        }
    }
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

// PLAN-limb-hinge-roll: for a bent leg, the rest hinge carried by thigh and shin (from the rest
// pelvis' axes) is one world hinge, perpendicular to both posed segments and equal to the posed
// joints' bend normal (D42). Returns whether the leg was bent clearly enough to check.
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
    // D42: the hinge is the posed joints' own bend normal, and a rest axis on the positive side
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
                        SCOPED_TRACE(::testing::Message()
                                     << suit::name(suit) << " phase " << m.stride_phase << " drop "
                                     << m.drop.numerical_value_in(mm) << " foot "
                                     << toUnderlying(leg.foot));
                        if (expectSharedLegHinge(rest, posed, leg)) ++bent;
                    }
                }
            }
        }
    }
    EXPECT_GT(bent, 0);
}

// PLAN-limb-hinge-roll smoke: a suit walking on a flat floor, stepped by stepWorld, its motion
// resolved as a renderer resolves it; at every tick every frame of torsoSkeletonPose is
// orthonormal and a bent leg's thigh and shin share the knee hinge.
TEST(LimbHingeSmokeTest, AWalkersLegsShareTheirKneeHingeAtEveryTickSteppedByStepWorld) {
    constexpr std::uint64_t k_walker = 4;
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(::testing::Message() << suit::name(suit));
        PlayerState walker = standing(suit, {0 * mm, 0 * mm, 0 * mm});
        walker.agent_id = k_walker;
        walker.vitals.energy = suit::describe(suit).energy;
        walker.vitals.armor = suit::describe(suit).armor;
        walker.body.grounded = true;
        WorldState world;
        world.agents.push_back(walker);
        PlayerInputState in;
        in.controls.view_yaw = yawToQuantum(20.0 * k_deg);
        in.controls.move_forward = true;
        in.controls.move_right = true;
        BodyMotionHold hold;
        int walking_ticks = 0;
        int bent_legs = 0;
        for (int t = 0; t < 300; ++t) {
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            WorldInput wi;
            wi.agent_inputs.push_back(AgentInput(in));
            WorldStepEvents events;
            world = stepWorld(world, wi, map, nullptr, &events);
            PlayerState const* author = nullptr;
            for (PlayerState const& a : world.agents) {
                if (a.agent_id == k_walker) author = &a;
            }
            ASSERT_NE(author, nullptr);
            if (walksOnFoot(*author)) ++walking_ticks;
            WeaponAim const aim = weaponAimOf(*author);
            BodyMotion const m = resolveBodyMotion(hold, *author, aim, toNanos(world.tick));
            SkeletonPose const rest = restSkeletonPose(*author, aim.frame);
            SkeletonPose const posed = torsoSkeletonPose(*author, aim.frame, m);
            for (BoneFrame const& f : posed.bones) {
                SCOPED_TRACE(::testing::Message() << "tick " << t);
                EXPECT_NEAR(magnitude(f.right), 1.0, 1e-9);
                EXPECT_NEAR(magnitude(f.forward), 1.0, 1e-9);
                EXPECT_NEAR(dot(f.right, f.forward), 0.0, 1e-9);
                expectDirNear(f.up, cross(f.right, f.forward), 1e-9);
            }
            for (LegBones const& leg : k_legs) {
                SCOPED_TRACE(::testing::Message()
                             << "tick " << t << " foot " << toUnderlying(leg.foot));
                if (expectSharedLegHinge(rest, posed, leg)) ++bent_legs;
            }
        }
        EXPECT_GT(walking_ticks, 0);
        EXPECT_GT(bent_legs, 0);
    }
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
            BodyMotion const m = leaningLike(withPhase(k_short_step, 0.7), base);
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

// All stride amplitudes zero: the phase alone changes nothing, with or without a drop.
TEST(TorsoSkeletonPoseStrideTest, ZeroAmplitudesAtAnyPhaseAreTheLegsWithoutAStride) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (BodyMotion const& base : k_drop_bases) {
            for (Length const d : {Length{}, k_drop}) {
                BodyMotion const plain = dropped(base, d);
                SkeletonPose const expected = torsoSkeletonPose(state, k_aims[1], plain);
                for (double const phase : {0.3, 0.8}) {
                    SkeletonPose const posed =
                        torsoSkeletonPose(state, k_aims[1], withPhase(plain, phase));
                    for (std::size_t i = 0; i < k_bone_count; ++i) {
                        SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                        expectSameFrame(expected.bones[i], posed.bones[i]);
                    }
                }
            }
        }
        SkeletonPose const rest = restSkeletonPose(state, k_aims[1]);
        SkeletonPose const phased = torsoSkeletonPose(state, k_aims[1], {.stride_phase = 0.4});
        for (std::size_t i = 0; i < k_bone_count; ++i) {
            expectSameFrame(rest.bones[i], phased.bones[i]);
        }
    }
}

// A sideways and a diagonal step, with and without a drop and beyond reach: the right foot's
// lateral offset from its rest place along T.right is in [0, 2|stride_right|] and the left's in
// [-2|stride_right|, 0] at every phase, so the legs never cross.
TEST(TorsoSkeletonPoseStrideTest, EachFootStaysOnItsOwnSideOfItsRestPlace) {
    constexpr Length k_tol = 1e-6 * mm;
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        Length const leg = restLegLength(suit);
        std::array<BodyMotion, 4> const steps = {
            BodyMotion{.stride_right = 60.0 * mm, .stride_lift = 30.0 * mm},
            BodyMotion{.stride_right = -60.0 * mm, .stride_lift = 30.0 * mm},
            BodyMotion{
                .stride_forward = 50.0 * mm, .stride_right = -50.0 * mm, .stride_lift = 25.0 * mm},
            BodyMotion{
                .stride_forward = leg * 0.3, .stride_right = leg * 0.3, .stride_lift = leg * 0.1}};
        for (BodyMotion const& step : steps) {
            for (Length const d : {Length{}, k_drop}) {
                Length const reach = abs(step.stride_right) * 2.0;
                for (int k = 0; k < 32; ++k) {
                    BodyMotion const m = dropped(withPhase(step, k / 32.0), d);
                    Vec3<double> const right =
                        bone(torsoSkeletonPose(state, k_aims[1], m), Bone::k_pelvis).right;
                    Length const r =
                        dot(footOffset(state, k_aims[1], m, Bone::k_right_foot), right);
                    Length const l = dot(footOffset(state, k_aims[1], m, Bone::k_left_foot), right);
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " phase " << k / 32.0
                                                      << " drop " << d.numerical_value_in(mm));
                    EXPECT_GE(r, -k_tol);
                    EXPECT_LE(r, reach + k_tol);
                    EXPECT_LE(l, k_tol);
                    EXPECT_GE(l, -reach - k_tol);
                }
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

}  // namespace
}  // namespace unbound
