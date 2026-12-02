/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// animation/skeleton_frame.hpp's bonePoint, boneDirection and restPointOn.
// restSkeletonPose itself is covered by skeleton_pose_test.
#include "src/unbound/animation/skeleton_frame.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/body_frame.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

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
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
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

// --- limbFrames ---

// Unit, mutually orthogonal, `cross(right, forward) == up`, within the documented 1e-9.
void expectOrthonormal(BoneFrame const& f) {
    EXPECT_NEAR(magnitude(f.right), 1.0, 1e-9);
    EXPECT_NEAR(magnitude(f.forward), 1.0, 1e-9);
    EXPECT_NEAR(magnitude(f.up), 1.0, 1e-9);
    EXPECT_NEAR(dot(f.right, f.forward), 0.0, 1e-9);
    EXPECT_NEAR(dot(f.right, f.up), 0.0, 1e-9);
    EXPECT_NEAR(dot(f.forward, f.up), 0.0, 1e-9);
    expectDirNear(f.up, cross(f.right, f.forward), 1e-9);
}

// `direction` (world) expressed along `from`'s axes, rebuilt on `onto`'s axes.
Vec3<double> carried(Vec3<double> const& direction, BoneFrame const& from, BoneFrame const& onto) {
    return onto.right * dot(direction, from.right) + onto.forward * dot(direction, from.forward) +
           onto.up * dot(direction, from.up);
}

using Joints = std::array<Vec3<Length>, 3>;

Vec3<Length> along(Vec3<double> const& d, double length_mm) { return d * (length_mm * mm); }

// A rest limb bent by about 90 degrees from `parent`'s origin.
Joints restLimb(BoneFrame const& parent) {
    Vec3<Length> const j1 = parent.origin + along(-parent.up, 300.0);
    return {parent.origin, j1, j1 + along(parent.forward, 260.0)};
}

// A posed limb from `j0`: first segment along `d_a`, second along `d_b`.
Joints posedLimb(Vec3<Length> const& j0, Vec3<double> const& d_a, Vec3<double> const& d_b) {
    Vec3<Length> const j1 = j0 + along(d_a, 300.0);
    return {j0, j1, j1 + along(d_b, 260.0)};
}

Vec3<double> restHinge(Joints const& rest) {
    return normalized(cross(normalized(rest[1] - rest[0]), normalized(rest[2] - rest[1])));
}

bool isFinite(Vec3<double> const& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

void expectFiniteOrthonormal(detail::LimbFrames const& limb) {
    for (BoneFrame const* f : {&limb.first, &limb.second}) {
        ASSERT_TRUE(isFinite(f->right) && isFinite(f->forward) && isFinite(f->up));
        expectOrthonormal(*f);
    }
}

void expectParentAxes(BoneFrame const& parent, BoneFrame const& f) {
    expectDirEq(parent.right, f.right);
    expectDirEq(parent.forward, f.forward);
    expectDirEq(parent.up, f.up);
}

// Bent poses with the segments' cross product on the rest hinge's side, and one against it.
std::array<std::pair<Vec3<double>, Vec3<double>>, 4> bentPoses(BoneFrame const& p) {
    return {std::pair{normalized(p.forward * 0.4 - p.up), normalized(p.forward + p.up * 0.3)},
            std::pair{normalized(p.right * 0.5 - p.up), normalized(p.right * -0.2 + p.forward)},
            std::pair{normalized(p.forward), normalized(p.up * 0.8 + p.right * 0.3)},
            std::pair{normalized(-p.up), normalized(-p.forward + p.right * 0.2)}};
}

TEST(LimbFramesTest, ALimbAtRestHasTheParentsAxesExactly) {
    BoneFrame const parent = tiltedFrame({310.0 * mm, -45.5 * mm, 990.25 * mm});
    Joints const rest = restLimb(parent);
    detail::LimbFrames const limb = detail::limbFrames(parent, rest, rest);
    expectVecEq(rest[0], limb.first.origin);
    expectVecEq(rest[1], limb.second.origin);
    expectParentAxes(parent, limb.first);
    expectParentAxes(parent, limb.second);
}

TEST(LimbFramesTest, ATranslatedLimbKeepsTheParentsAxes) {
    BoneFrame const parent = tiltedFrame({});
    Joints const rest = restLimb(parent);
    Vec3<Length> const shift{125.0 * mm, -40.0 * mm, 18.0 * mm};
    Joints const posed = {rest[0] + shift, rest[1] + shift, rest[2] + shift};
    detail::LimbFrames const limb = detail::limbFrames(parent, rest, posed);
    expectVecEq(posed[0], limb.first.origin);
    expectVecEq(posed[1], limb.second.origin);
    for (BoneFrame const* f : {&limb.first, &limb.second}) {
        expectDirNear(parent.right, f->right, 1e-9);
        expectDirNear(parent.forward, f->forward, 1e-9);
        expectDirNear(parent.up, f->up, 1e-9);
    }
}

TEST(LimbFramesTest, ABentLimbsBonesShareOneHingePerpendicularToBothSegments) {
    BoneFrame const parent = tiltedFrame({310.0 * mm, -45.5 * mm, 990.25 * mm});
    Joints const rest = restLimb(parent);
    Vec3<double> const n0 = restHinge(rest);
    for (auto const& [d_a, d_b] : bentPoses(parent)) {
        Joints const posed = posedLimb(parent.origin + along(parent.right, 50.0), d_a, d_b);
        detail::LimbFrames const limb = detail::limbFrames(parent, rest, posed);
        expectFiniteOrthonormal(limb);
        expectVecEq(posed[0], limb.first.origin);
        expectVecEq(posed[1], limb.second.origin);
        expectDirNear(d_a, carried(normalized(rest[1] - rest[0]), parent, limb.first), 1e-9);
        expectDirNear(d_b, carried(normalized(rest[2] - rest[1]), parent, limb.second), 1e-9);
        Vec3<double> const n = carried(n0, parent, limb.first);
        expectDirNear(n, carried(n0, parent, limb.second), 1e-9);
        EXPECT_NEAR(dot(n, d_a), 0.0, 1e-9);
        EXPECT_NEAR(dot(n, d_b), 0.0, 1e-9);
        // The segments' own bend normal, its sign fixed by the rest joints (no per-pose flip).
        expectDirNear(normalized(cross(d_a, d_b)), n, 1e-9);
    }
}

TEST(LimbFramesTest, AMarkerOffTheRestBendPlaneStaysOnItsSideOfThePosedBendPlane) {
    BoneFrame const parent = tiltedFrame({});
    Joints const rest = restLimb(parent);
    Vec3<double> const n0 = restHinge(rest);
    // Every bent pose of a first segment, the second swept a full turn about it at two bends:
    // the posed bend plane's normal `cross(d_a, d_b)` takes every side of `n0`.
    auto const fixed = bentPoses(parent);
    std::vector<std::pair<Vec3<double>, Vec3<double>>> poses(fixed.begin(), fixed.end());
    for (Vec3<double> const& d_a : {normalized(parent.forward * 0.2 - parent.up),
                                    normalized(parent.right + parent.up * 0.5)}) {
        Vec3<double> const u = normalized(cross(n0, d_a));
        Vec3<double> const v = cross(d_a, u);
        for (double const bend : {20.0 * k_deg, 110.0 * k_deg}) {
            for (int i = 0; i < 24; ++i) {
                double const t = 15.0 * k_deg * i;
                poses.emplace_back(d_a, d_a * std::cos(bend) +
                                            (u * std::cos(t) + v * std::sin(t)) * std::sin(bend));
            }
        }
    }
    int checked = 0;
    for (auto const& [d_a, d_b] : poses) {
        detail::LimbFrames const limb =
            detail::limbFrames(parent, rest, posedLimb(parent.origin, d_a, d_b));
        Vec3<double> const bend_normal = cross(d_a, d_b);  // geometric, from the posed joints
        for (auto const& [rest_axis, first_axis, second_axis] :
             {std::tuple{parent.right, limb.first.right, limb.second.right},
              std::tuple{parent.forward, limb.first.forward, limb.second.forward},
              std::tuple{parent.up, limb.first.up, limb.second.up}}) {
            double const rest_side = dot(rest_axis, n0);
            if (std::abs(rest_side) < 0.1) continue;
            ++checked;
            EXPECT_GT(dot(first_axis, bend_normal) * rest_side, 0.0);
            EXPECT_GT(dot(second_axis, bend_normal) * rest_side, 0.0);
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(LimbFramesTest, AlmostStraightOnEitherSideOfTheThresholdGivesFiniteOrthonormalFrames) {
    BoneFrame const parent = tiltedFrame({});
    Joints const rest = restLimb(parent);
    Vec3<double> const d_a = normalized(parent.forward * 0.3 - parent.up);
    Vec3<double> const across = normalized(cross(d_a, parent.right));
    double const threshold_angle = std::asin(k_limb_straight_sine);
    for (double const factor : {0.0, 0.5, 0.999, 1.001, 2.0}) {
        SCOPED_TRACE(::testing::Message() << "factor " << factor);
        double const angle = threshold_angle * factor;
        Vec3<double> const d_b = d_a * std::cos(angle) + across * std::sin(angle);
        detail::LimbFrames const limb =
            detail::limbFrames(parent, rest, posedLimb(parent.origin, d_a, d_b));
        expectFiniteOrthonormal(limb);
        expectDirNear(d_a, carried(normalized(rest[1] - rest[0]), parent, limb.first), 1e-9);
        expectDirNear(d_b, carried(normalized(rest[2] - rest[1]), parent, limb.second), 1e-9);
    }
}

TEST(LimbFramesTest, AnExactlyStraightLimbTakesTheReferenceSide) {
    BoneFrame const parent = tiltedFrame({});
    Joints const rest = restLimb(parent);
    Vec3<double> const n0 = restHinge(rest);
    for (Vec3<double> const& d :
         {normalized(parent.forward - parent.up), normalized(parent.up + parent.right * 0.4)}) {
        detail::LimbFrames const limb =
            detail::limbFrames(parent, rest, posedLimb(parent.origin, d, d));
        expectFiniteOrthonormal(limb);
        // Both bones carry the rest hinge onto the reference side made orthogonal to the limb.
        Vec3<double> const side = normalized(n0 - d * dot(d, n0));
        expectDirNear(side, carried(n0, parent, limb.first), 1e-9);
        expectDirNear(side, carried(n0, parent, limb.second), 1e-9);
    }
}

TEST(LimbFramesTest, AStraightLimbAlongTheReferenceHingeStaysFiniteAndOrthonormal) {
    BoneFrame const parent = tiltedFrame({});
    Joints const rest = restLimb(parent);
    Vec3<double> const n0 = restHinge(rest);
    for (Vec3<double> const& d : {n0, -n0}) {
        detail::LimbFrames const limb =
            detail::limbFrames(parent, rest, posedLimb(parent.origin, d, d));
        expectFiniteOrthonormal(limb);
        expectDirNear(d, carried(normalized(rest[1] - rest[0]), parent, limb.first), 1e-9);
        expectDirNear(d, carried(normalized(rest[2] - rest[1]), parent, limb.second), 1e-9);
    }
}

TEST(LimbFramesTest, AZeroLengthSegmentKeepsTheParentsAxes) {
    BoneFrame const parent = tiltedFrame({});
    Joints const rest = restLimb(parent);
    Vec3<double> const d = normalized(parent.forward + parent.right * 0.5);
    Vec3<Length> const end = parent.origin + along(d, 300.0);
    detail::LimbFrames const no_second =
        detail::limbFrames(parent, rest, {parent.origin, end, end});
    expectFiniteOrthonormal(no_second);
    expectVecEq(end, no_second.second.origin);
    expectParentAxes(parent, no_second.second);
    detail::LimbFrames const no_first =
        detail::limbFrames(parent, rest, {parent.origin, parent.origin, end});
    expectFiniteOrthonormal(no_first);
    expectVecEq(parent.origin, no_first.first.origin);
    expectParentAxes(parent, no_first.first);
}

TEST(LimbFramesTest, SweepingTheEndAFullTurnWhileBentTurnsTheFramesWithoutAFlip) {
    BoneFrame const parent = tiltedFrame({});
    Joints const rest = restLimb(parent);
    Vec3<double> const n0 = restHinge(rest);
    Vec3<double> const d_a = normalized(parent.forward * 0.2 - parent.up);
    // The second segment sweeps a full turn about the first, staying bent by 70 degrees; the
    // bend normal is along r at t == 0 and crosses `dot(cross(d_a, d_b), r) == 0` at +-90
    // degrees, where the frames must stay continuous.
    Vec3<double> const u = normalized(cross(n0, d_a));
    Vec3<double> const v = cross(d_a, u);
    constexpr int k_steps = 720;
    double const bend = 70.0 * k_deg;
    double const step = 360.0 * k_deg / k_steps;
    std::optional<detail::LimbFrames> previous;
    bool crossed = false;
    for (int i = 0; i <= k_steps; ++i) {
        double const t = -180.0 * k_deg + step * i;
        Vec3<double> const d_b =
            d_a * std::cos(bend) + (u * std::cos(t) + v * std::sin(t)) * std::sin(bend);
        detail::LimbFrames const limb =
            detail::limbFrames(parent, rest, posedLimb(parent.origin, d_a, d_b));
        expectFiniteOrthonormal(limb);
        if (dot(cross(d_a, d_b), n0) < 0.0) crossed = true;
        if (previous) {
            SCOPED_TRACE(::testing::Message() << "step " << i);
            // The hinge turns by the sweep's step about d_a; a flip would jump by order 1.
            EXPECT_LT(
                magnitude(carried(n0, parent, limb.first) - carried(n0, parent, previous->first)),
                2.0 * step);
            for (auto const& [now, before] : {std::pair{&limb.first, &previous->first},
                                              std::pair{&limb.second, &previous->second}}) {
                EXPECT_LT(magnitude(now->right - before->right), 3.0 * step);
                EXPECT_LT(magnitude(now->forward - before->forward), 3.0 * step);
                EXPECT_LT(magnitude(now->up - before->up), 3.0 * step);
            }
        }
        previous = limb;
    }
    EXPECT_TRUE(crossed);
}

// limbFrames' precondition on the limbs the poses feed it: every suit's rest arms and legs are
// bent past k_limb_straight_sine.
TEST(LimbFramesTest, EverySuitsRestArmsAndLegsAreBentPastTheStraightThreshold) {
    struct Limb {
        Bone a;
        Bone b;
        Bone c;
    };
    std::array<Limb, 4> const limbs = {
        Limb{Bone::k_left_upper_arm, Bone::k_left_forearm, Bone::k_left_hand},
        Limb{Bone::k_right_upper_arm, Bone::k_right_forearm, Bone::k_right_hand},
        Limb{Bone::k_left_thigh, Bone::k_left_shin, Bone::k_left_foot},
        Limb{Bone::k_right_thigh, Bone::k_right_shin, Bone::k_right_foot}};
    for (suit::SuitType const suit : k_suits) {
        SkeletonPose const pose = restSkeletonPose(standing(suit), k_aims[0]);
        for (Limb const& l : limbs) {
            SCOPED_TRACE(::testing::Message()
                         << "suit " << static_cast<int>(suit) << " limb " << toUnderlying(l.a));
            Vec3<Length> const j0 = pose.bones[toUnderlying(l.a)].origin;
            Vec3<Length> const j1 = pose.bones[toUnderlying(l.b)].origin;
            Vec3<Length> const j2 = pose.bones[toUnderlying(l.c)].origin;
            ASSERT_GT(magnitude(j1 - j0), 1e-9 * mm);
            ASSERT_GT(magnitude(j2 - j1), 1e-9 * mm);
            EXPECT_GE(magnitude(cross(normalized(j1 - j0), normalized(j2 - j1))),
                      k_limb_straight_sine);
        }
    }
}

}  // namespace
}  // namespace unbound
