// PLAN-movable-rig: animation/skeleton_frame.hpp's bonePoint, boneDirection and restPointOn.
// restSkeletonPose itself is covered by skeleton_pose_test.
#include "src/unbound/animation/skeleton_frame.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "src/unbound/animation/body_frame.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_deg = std::numbers::pi / 180.0;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

std::array<Vec3<double>, 3> const k_aims = {aimDirFromYawPitch(0.0, 0.0),
                                            aimDirFromYawPitch(70.0 * k_deg, 25.0 * k_deg),
                                            aimDirFromYawPitch(215.0 * k_deg, -40.0 * k_deg)};

// Offsets on and off the body, including negative components.
std::array<FrameOffsetMm, 3> const k_offsets = {
    FrameOffsetMm{.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm},
    FrameOffsetMm{.right = 140 * mm, .forward = -90 * mm, .up = 1300 * mm},
    FrameOffsetMm{.right = -260 * mm, .forward = 180 * mm, .up = 420 * mm}};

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

PlayerState standing(suit::SuitType suit) {
    PlayerState state;
    state.suit_type = suit;
    state.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.body.prev_position = state.body.position;
    return state;
}

// `v` turned by `angle` about the unit `axis` (Rodrigues).
Vec3<double> rotated(Vec3<double> const& v, Vec3<double> const& axis, double angle) {
    double const c = std::cos(angle);
    double const s = std::sin(angle);
    return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1.0 - c));
}

// An orthonormal right-handed frame that is neither upright nor on the heading.
BoneFrame tiltedFrame(Vec3<Length> const& origin) {
    Vec3<double> const axis = normalized(Vec3<double>{0.3, -0.5, 0.8});
    double const angle = 0.9;
    return BoneFrame{.origin = origin,
                     .right = rotated({1.0, 0.0, 0.0}, axis, angle),
                     .forward = rotated({0.0, 1.0, 0.0}, axis, angle),
                     .up = rotated({0.0, 0.0, 1.0}, axis, angle)};
}

Vec3<Length> lengthsOf(FrameOffsetMm const& o) {
    return Vec3<Length>{MilliMeterF64{o.right}, MilliMeterF64{o.forward}, MilliMeterF64{o.up}};
}

// --- bonePoint ---

TEST(BonePointTest, AZeroOffsetIsTheOriginExactly) {
    BoneFrame const frame = tiltedFrame({310.0 * mm, -45.5 * mm, 990.25 * mm});
    expectVecEq(frame.origin, bonePoint(frame, FrameOffsetMm{}));
}

TEST(BonePointTest, IsTheOriginPlusTheAxesTimesTheOffset) {
    BoneFrame const frame = tiltedFrame({310.0 * mm, -45.5 * mm, 990.25 * mm});
    for (FrameOffsetMm const& o : k_offsets) {
        Vec3<Length> const l = lengthsOf(o);
        expectVecNear(frame.origin + frame.right * l.x + frame.forward * l.y + frame.up * l.z,
                      bonePoint(frame, o), 1e-9 * mm);
    }
}

// --- boneDirection ---

TEST(BoneDirectionTest, IsTheAxesWeightedByTheComponents) {
    BoneFrame const frame = tiltedFrame({});
    Vec3<double> const d{0.2, -0.7, 0.4};
    expectDirNear(frame.right * d.x + frame.forward * d.y + frame.up * d.z, boneDirection(frame, d),
                  1e-15);
    expectDirNear(frame.right, boneDirection(frame, {1.0, 0.0, 0.0}), 1e-15);
    expectDirNear(frame.forward, boneDirection(frame, {0.0, 1.0, 0.0}), 1e-15);
    expectDirNear(frame.up, boneDirection(frame, {0.0, 0.0, 1.0}), 1e-15);
}

TEST(BoneDirectionTest, IsLinearInTheDirection) {
    BoneFrame const frame = tiltedFrame({});
    Vec3<double> const a{0.2, -0.7, 0.4};
    Vec3<double> const b{-1.5, 0.25, 2.0};
    expectDirNear(boneDirection(frame, a) * 2.5 + boneDirection(frame, b) * -0.5,
                  boneDirection(frame, a * 2.5 + b * -0.5), 1e-12);
    expectDirEq(Vec3<double>{}, boneDirection(frame, Vec3<double>{}));
}

TEST(BoneDirectionTest, AUnitDirectionInAnOrthonormalFrameStaysUnitAndKeepsAngles) {
    BoneFrame const frame = tiltedFrame({});
    Vec3<double> const a = normalized(Vec3<double>{0.2, -0.7, 0.4});
    Vec3<double> const b = normalized(Vec3<double>{-0.6, 0.1, 0.9});
    EXPECT_NEAR(magnitude(boneDirection(frame, a)), 1.0, 1e-12);
    EXPECT_NEAR(magnitude(boneDirection(frame, b)), 1.0, 1e-12);
    EXPECT_NEAR(dot(boneDirection(frame, a), boneDirection(frame, b)), dot(a, b), 1e-12);
}

TEST(BoneDirectionTest, OnEveryRestBoneItIsTheHeadingFrameDirectionBitForBit) {
    Vec3<double> const d = normalized(Vec3<double>{0.3, 0.8, -0.5});
    for (suit::SuitType const suit : k_suits) {
        for (Vec3<double> const& aim : k_aims) {
            detail::HeadingBasis const h = detail::headingBasis(aim);
            Vec3<double> const expected =
                h.right * d.x + h.horizontal * d.y + Vec3<double>{0.0, 0.0, 1.0} * d.z;
            SkeletonPose const pose = restSkeletonPose(standing(suit), aim);
            for (std::size_t i = 0; i < k_bone_count; ++i) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                expectDirEq(expected, boneDirection(pose.bones[i], d));
            }
        }
    }
}

// --- restPointOn ---

TEST(RestPointOnTest, IsBonePointOfTheOffsetFromTheBonesJoint) {
    for (suit::SuitType const suit : k_suits) {
        SkeletonPose pose = restSkeletonPose(standing(suit), k_aims[1]);
        pose.bones[toUnderlying(Bone::k_chest)] = tiltedFrame({50.0 * mm, 60.0 * mm, 1400.0 * mm});
        FrameOffsetMm const j = suitSkeleton(suit).joint[toUnderlying(Bone::k_chest)];
        for (FrameOffsetMm const& o : k_offsets) {
            FrameOffsetMm const local{
                .right = o.right - j.right, .forward = o.forward - j.forward, .up = o.up - j.up};
            expectVecEq(bonePoint(pose.bones[toUnderlying(Bone::k_chest)], local),
                        restPointOn(suit, pose, Bone::k_chest, o));
        }
    }
}

TEST(RestPointOnTest, OnTheRestPoseItIsBodyPointForEveryBone) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (Vec3<double> const& aim : k_aims) {
            SkeletonPose const pose = restSkeletonPose(state, aim);
            detail::HeadingBasis const h = detail::headingBasis(aim);
            for (std::size_t i = 0; i < k_bone_count; ++i) {
                auto const bone = static_cast<Bone>(i);
                for (FrameOffsetMm const& o : k_offsets) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
                    expectVecNear(detail::bodyPoint(state, h, o), restPointOn(suit, pose, bone, o),
                                  1e-6 * mm);
                }
            }
        }
    }
}

TEST(RestPointOnTest, TheBonesOwnJointIsItsOriginExactly) {
    for (suit::SuitType const suit : k_suits) {
        SkeletonPose pose = restSkeletonPose(standing(suit), k_aims[2]);
        pose.bones[toUnderlying(Bone::k_head)] = tiltedFrame({-3.0 * mm, 7.0 * mm, 1700.0 * mm});
        for (std::size_t i = 0; i < k_bone_count; ++i) {
            auto const bone = static_cast<Bone>(i);
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " bone " << i);
            expectVecEq(pose.bones[i].origin,
                        restPointOn(suit, pose, bone, suitSkeleton(suit).joint[i]));
        }
    }
}

TEST(RestPointOnTest, MovingAnotherBoneLeavesThePointUnchanged) {
    for (suit::SuitType const suit : k_suits) {
        SkeletonPose const rest = restSkeletonPose(standing(suit), k_aims[1]);
        for (std::size_t moved = 0; moved < k_bone_count; ++moved) {
            SkeletonPose pose = rest;
            pose.bones[moved] = tiltedFrame(rest.bones[moved].origin +
                                            Vec3<Length>{40.0 * mm, -25.0 * mm, 10.0 * mm});
            for (std::size_t i = 0; i < k_bone_count; ++i) {
                if (i == moved) continue;
                auto const bone = static_cast<Bone>(i);
                for (FrameOffsetMm const& o : k_offsets) {
                    SCOPED_TRACE(::testing::Message()
                                 << suit::name(suit) << " moved " << moved << " read " << i);
                    expectVecEq(restPointOn(suit, rest, bone, o), restPointOn(suit, pose, bone, o));
                }
            }
        }
    }
}

// Turning and translating the bone's frame carries every point on it rigidly: its coordinates in
// the bone's frame, and so its distance to the bone's origin, are kept.
TEST(RestPointOnTest, TurningAndTranslatingTheBoneCarriesThePointRigidly) {
    for (suit::SuitType const suit : k_suits) {
        SkeletonPose const rest = restSkeletonPose(standing(suit), k_aims[0]);
        for (Bone const bone : {Bone::k_pelvis, Bone::k_chest, Bone::k_head, Bone::k_left_forearm,
                                Bone::k_right_shin}) {
            BoneFrame const& before = rest.bones[toUnderlying(bone)];
            SkeletonPose pose = rest;
            BoneFrame const after =
                tiltedFrame(before.origin + Vec3<Length>{-120.0 * mm, 35.0 * mm, 80.0 * mm});
            pose.bones[toUnderlying(bone)] = after;
            FrameOffsetMm const j = suitSkeleton(suit).joint[toUnderlying(bone)];
            for (FrameOffsetMm const& o : k_offsets) {
                SCOPED_TRACE(::testing::Message()
                             << suit::name(suit) << " bone " << static_cast<int>(bone));
                Vec3<Length> const d0 = restPointOn(suit, rest, bone, o) - before.origin;
                Vec3<Length> const d1 = restPointOn(suit, pose, bone, o) - after.origin;
                EXPECT_QUANTITY_NEAR(magnitude(d0), magnitude(d1), 1e-9 * mm);
                EXPECT_QUANTITY_NEAR(
                    magnitude(lengthsOf(FrameOffsetMm{.right = o.right - j.right,
                                                      .forward = o.forward - j.forward,
                                                      .up = o.up - j.up})),
                    magnitude(d1), 1e-9 * mm);
                EXPECT_QUANTITY_NEAR(dot(d0, before.right), dot(d1, after.right), 1e-9 * mm);
                EXPECT_QUANTITY_NEAR(dot(d0, before.forward), dot(d1, after.forward), 1e-9 * mm);
                EXPECT_QUANTITY_NEAR(dot(d0, before.up), dot(d1, after.up), 1e-9 * mm);
            }
        }
    }
}

}  // namespace
}  // namespace unbound
