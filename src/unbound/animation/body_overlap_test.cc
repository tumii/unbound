/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// bodySelfOverlaps (body_overlap.hpp) against its Doxygen. The rest pose
// of every suit is clip-free in the core layer; a forearm turned into the chest is reported against
// the chest; the result is sorted, skips the backpack and adjacent pairs, is anchored on the world
// lattice and deterministic. No part size or depth value is pinned.
#include "src/unbound/animation/body_overlap.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr double k_lattice_mm = 4.0;

PlayerState standing(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.grounded = true;
    return state;
}

std::size_t indexOf(BodyPartKind kind, BodySide side) {
    std::size_t const k = toUnderlying(kind);
    if (side == BodySide::k_center) return k;
    std::size_t const in_side = k - k_body_center_part_count;
    return k_body_center_part_count + (side == BodySide::k_right ? k_body_side_part_count : 0) +
           in_side;
}

// `v` turned by `angle` about the unit `axis` (Rodrigues).
Vec3<double> turned(Vec3<double> const& v, Vec3<double> const& axis, double angle) {
    return v * std::cos(angle) + cross(axis, v) * std::sin(angle) +
           axis * (dot(axis, v) * (1.0 - std::cos(angle)));
}

Vec3<double> mmOf(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

// The rest pose with the right forearm (and the hand it carries) turned about the elbow so that
// the forearm points at the chest centre: a rigid turn of the forearm and hand bones.
SkeletonPose forearmIntoChest(PlayerState const& state, Vec3<double> const& aim) {
    SkeletonPose pose = restSkeletonPose(state, aim);
    BoneFrame& forearm = pose.bones[toUnderlying(Bone::k_right_forearm)];
    BoneFrame& hand = pose.bones[toUnderlying(Bone::k_right_hand)];
    BodyPartPoses const rest = bodyPartPosesOn(state, pose, BodyLayer::k_core);
    Vec3<double> const elbow = mmOf(forearm.origin);
    Vec3<double> const along = mmOf(hand.origin) - elbow;
    Vec3<double> const to_chest =
        mmOf(rest.parts[indexOf(BodyPartKind::k_chest, BodySide::k_center)].a) - elbow;
    Vec3<double> const from = normalized(along);
    Vec3<double> const to = normalized(to_chest);
    Vec3<double> const axis = normalized(cross(from, to));
    double const angle = std::acos(std::clamp(dot(from, to), -1.0, 1.0));
    for (BoneFrame* bone : {&forearm, &hand}) {
        Vec3<double> const rel = turned(mmOf(bone->origin) - elbow, axis, angle) + elbow;
        bone->origin = Vec3<Length>{rel.x * mm, rel.y * mm, rel.z * mm};
        bone->right = turned(bone->right, axis, angle);
        bone->forward = turned(bone->forward, axis, angle);
        bone->up = turned(bone->up, axis, angle);
    }
    return pose;
}

// Every bone at the pelvis's frame: a pose in which many parts share volume.
SkeletonPose collapsed(PlayerState const& state, Vec3<double> const& aim) {
    SkeletonPose pose = restSkeletonPose(state, aim);
    BoneFrame const pelvis = pose.bones[toUnderlying(Bone::k_pelvis)];
    for (BoneFrame& bone : pose.bones) bone = pelvis;
    return pose;
}

TEST(BodySelfOverlapsTest, TheRestPoseOfEverySuitIsClipFreeInTheCoreLayer) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        for (double const yaw : {0.0, 1.1, 3.9}) {
            std::vector<PartOverlap> const overlaps =
                bodySelfOverlaps(state, restSkeletonPose(state, aimDirFromYawPitch(yaw, 0.0)),
                                 BodyLayer::k_core, k_lattice_mm);
            EXPECT_TRUE(overlaps.empty()) << suit::name(suit) << " yaw " << yaw << ": "
                                          << (overlaps.empty() ? 0 : overlaps.front().first) << "-"
                                          << (overlaps.empty() ? 0 : overlaps.front().second);
        }
    }
}

TEST(BodySelfOverlapsTest, AForearmTurnedIntoTheChestIsReportedAgainstTheChest) {
    std::size_t const chest = indexOf(BodyPartKind::k_chest, BodySide::k_center);
    std::size_t const forearm = indexOf(BodyPartKind::k_forearm, BodySide::k_right);
    std::size_t const hand = indexOf(BodyPartKind::k_hand, BodySide::k_right);
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        std::vector<PartOverlap> const overlaps =
            bodySelfOverlaps(state, forearmIntoChest(state, aimDirFromYawPitch(0.5, 0.0)),
                             BodyLayer::k_core, k_lattice_mm);
        ASSERT_FALSE(overlaps.empty()) << suit::name(suit);
        bool found = false;
        for (PartOverlap const& o : overlaps) {
            if (o.first == chest && (o.second == forearm || o.second == hand)) {
                found = true;
                EXPECT_GT(o.depth_mm, 0.0) << suit::name(suit);
            }
        }
        EXPECT_TRUE(found) << suit::name(suit);
    }
}

void expectWellFormed(std::vector<PartOverlap> const& overlaps, PlayerState const& state,
                      SkeletonPose const& pose, BodyLayer layer) {
    BodyPartPoses const parts = bodyPartPosesOn(state, pose, layer);
    for (std::size_t i = 0; i < overlaps.size(); ++i) {
        PartOverlap const& o = overlaps[i];
        ASSERT_LT(o.first, o.second);
        ASSERT_LT(o.second, parts.count);
        EXPECT_GT(o.depth_mm, 0.0);
        EXPECT_TRUE(std::isfinite(o.depth_mm));
        BodyPartPose const& a = parts.parts[o.first];
        BodyPartPose const& b = parts.parts[o.second];
        EXPECT_NE(a.kind, BodyPartKind::k_backpack);
        EXPECT_NE(b.kind, BodyPartKind::k_backpack);
        EXPECT_FALSE(partsAdjacent(a.kind, a.side, b.kind, b.side)) << o.first << " " << o.second;
        if (i > 0) {
            PartOverlap const& p = overlaps[i - 1];
            EXPECT_TRUE(p.first < o.first || (p.first == o.first && p.second < o.second)) << i;
        }
    }
}

TEST(BodySelfOverlapsTest, IsSortedWithoutTheBackpackOrAdjacentPairs) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        Vec3<double> const aim = aimDirFromYawPitch(2.0, 0.3);
        for (BodyLayer const layer : {BodyLayer::k_core, BodyLayer::k_drawn}) {
            for (SkeletonPose const& pose : {forearmIntoChest(state, aim), collapsed(state, aim)}) {
                std::vector<PartOverlap> const overlaps =
                    bodySelfOverlaps(state, pose, layer, k_lattice_mm);
                expectWellFormed(overlaps, state, pose, layer);
            }
        }
        std::vector<PartOverlap> const many =
            bodySelfOverlaps(state, collapsed(state, aim), BodyLayer::k_core, k_lattice_mm);
        EXPECT_GT(many.size(), 1u) << suit::name(suit);
    }
}

// The depth is the largest min(-outside_first, -outside_second) over the shared lattice points,
// so no lattice point near the reported pair is deeper in both.
TEST(BodySelfOverlapsTest, TheDepthIsAtLeastThatOfEverySharedLatticePointSampled) {
    PlayerState const state = standing(suit::SuitType::k_medium);
    SkeletonPose const pose = forearmIntoChest(state, aimDirFromYawPitch(0.5, 0.0));
    BodyPartPoses const parts = bodyPartPosesOn(state, pose, BodyLayer::k_core);
    std::vector<PartOverlap> const overlaps =
        bodySelfOverlaps(state, pose, BodyLayer::k_core, k_lattice_mm);
    ASSERT_FALSE(overlaps.empty());
    for (PartOverlap const& o : overlaps) {
        BodyPartPose const& a = parts.parts[o.first];
        BodyPartPose const& b = parts.parts[o.second];
        Vec3<double> const centre = mmOf(a.a);
        double sampled = 0.0;
        int const n = 60;
        for (int i = -n; i <= n; ++i) {
            for (int j = -n; j <= n; ++j) {
                for (int k = -n; k <= n; ++k) {
                    double const x = (std::round(centre.x / k_lattice_mm) + i) * k_lattice_mm;
                    double const y = (std::round(centre.y / k_lattice_mm) + j) * k_lattice_mm;
                    double const z = (std::round(centre.z / k_lattice_mm) + k) * k_lattice_mm;
                    Vec3<Length> const p{x * mm, y * mm, z * mm};
                    double const in_a = -posedBodyPartOutsideMm(state, BodyLayer::k_core, a, p);
                    if (in_a <= 0.0) continue;
                    double const in_b = -posedBodyPartOutsideMm(state, BodyLayer::k_core, b, p);
                    if (in_b <= 0.0) continue;
                    sampled = std::max(sampled, std::min(in_a, in_b));
                }
            }
        }
        EXPECT_GE(o.depth_mm, sampled - 1e-9) << o.first << " " << o.second;
    }
}

TEST(BodySelfOverlapsTest, TranslatingThePoseByWholeLatticeStepsGivesTheSameResult) {
    Vec3<Length> const shift{100.0 * k_lattice_mm * mm, -300.0 * k_lattice_mm * mm,
                             20.0 * k_lattice_mm * mm};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = standing(suit);
        SkeletonPose const pose = forearmIntoChest(state, aimDirFromYawPitch(0.5, 0.0));
        SkeletonPose moved = pose;
        for (BoneFrame& bone : moved.bones) bone.origin = bone.origin + shift;
        std::vector<PartOverlap> const before =
            bodySelfOverlaps(state, pose, BodyLayer::k_core, k_lattice_mm);
        std::vector<PartOverlap> const after =
            bodySelfOverlaps(state, moved, BodyLayer::k_core, k_lattice_mm);
        ASSERT_EQ(before.size(), after.size()) << suit::name(suit);
        for (std::size_t i = 0; i < before.size(); ++i) {
            EXPECT_EQ(before[i].first, after[i].first);
            EXPECT_EQ(before[i].second, after[i].second);
            EXPECT_NEAR(before[i].depth_mm, after[i].depth_mm, 1e-6);
        }
    }
}

TEST(BodySelfOverlapsTest, IsDeterministic) {
    PlayerState const state = standing(suit::SuitType::k_heavy);
    SkeletonPose const pose = collapsed(state, aimDirFromYawPitch(0.2, 0.0));
    std::vector<PartOverlap> const a = bodySelfOverlaps(state, pose, BodyLayer::k_core, 4.0);
    std::vector<PartOverlap> const b = bodySelfOverlaps(state, pose, BodyLayer::k_core, 4.0);
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(a[i].first, b[i].first);
        EXPECT_EQ(a[i].second, b[i].second);
        EXPECT_EQ(a[i].depth_mm, b[i].depth_mm);
    }
}

}  // namespace
}  // namespace unbound
