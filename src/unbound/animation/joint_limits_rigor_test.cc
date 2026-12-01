/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A4 on the baked tables ("src/unbound/animation/joint_limits_<suit>.jlt",
// :joint_limit_tables); A1, A5, A6, A7 and the smoke are in joint_limits_scenarios_test.cc.
//   A4 (asserted): poses inside random allowed leaves, at random trunk angles in range, with a
//   random hand (foot) orientation, have no overlap between a limb part and a non-adjacent trunk
//   part (bodySelfOverlaps, core, 2 mm).
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <numbers>
#include <optional>
#include <random>
#include <string>
#include <tuple>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_overlap.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/joint_angles.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_deg = std::numbers::pi / 180.0;
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

std::vector<std::byte> readBaked(suit::SuitType suit) {
    std::string const path =
        "src/unbound/animation/joint_limits_" + std::string(suit::name(suit)) + ".jlt";
    std::ifstream in(path, std::ios::binary);
    EXPECT_TRUE(in.good()) << path;
    std::vector<char> chars((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(chars.size());
    std::memcpy(bytes.data(), chars.data(), chars.size());
    return bytes;
}

JointLimitTable const& baked(suit::SuitType suit) {
    static std::array<std::optional<JointLimitTable>, 3> tables;
    std::optional<JointLimitTable>& t = tables[toUnderlying(suit)];
    if (!t) {
        std::vector<std::byte> const bytes = readBaked(suit);
        t = parseJointLimitTable(std::span<std::byte const>(bytes));
    }
    EXPECT_TRUE(t.has_value()) << suit::name(suit);
    return *t;
}

PlayerState stateOf(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.grounded = true;
    return state;
}

// `pose` with `limb` posed at directions `d` the way the table's guarantee assumes: the shoulder
// (hip) at its rest offset on the parent, the joints from limbJointsFrom, the two bones from
// detail::limbFrames with the parent's axes and the rest joints carried by the parent, the hand
// (foot) rigid with the forearm (shin) at the new wrist (ankle).
SkeletonPose withLimb(suit::SuitType suit, SkeletonPose pose, Limb limb, LimbDirections const& d) {
    LimbBones const b = limbBones(limb);
    Skeleton const& s = suitSkeleton(suit);
    BoneFrame const parent = pose.bones[toUnderlying(b.parent)];
    std::array<Vec3<Length>, 3> const rest = {
        restPointOn(suit, pose, b.parent, s.joint[toUnderlying(b.first)]),
        restPointOn(suit, pose, b.parent, s.joint[toUnderlying(b.second)]),
        restPointOn(suit, pose, b.parent, s.joint[toUnderlying(b.end)])};
    std::array<Vec3<Length>, 2> const j = limbJointsFrom(suit, limb, parent, d);
    detail::LimbFrames const frames = detail::limbFrames(parent, rest, {rest[0], j[0], j[1]});
    pose.bones[toUnderlying(b.first)] = frames.first;
    pose.bones[toUnderlying(b.second)] = frames.second;
    BoneFrame end = frames.second;
    end.origin = j[1];
    pose.bones[toUnderlying(b.end)] = end;
    return pose;
}

// --- A4 ---

bool isTrunk(BodyPartPose const& p) {
    return p.side == BodySide::k_center && p.kind != BodyPartKind::k_backpack;
}

void rigorFor(suit::SuitType suit, LimbKind kind, int leaves_n, std::uint32_t seed) {
    JointLimitTable const& table = baked(suit);
    LimbLimitTree const& tree = limbTree(table, kind);
    std::vector<LimitLeaf> allowed;
    for (LimitLeaf const& l : limitLeaves(tree)) {
        if (l.state == LimitNodeState::k_allowed) allowed.push_back(l);
    }
    ASSERT_FALSE(allowed.empty());
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    std::uniform_int_distribution<std::size_t> pick(0, allowed.size() - 1);
    auto const within = [&](AngleRange r) { return r.min + (r.max - r.min) * unit(rng); };
    PlayerState const state = stateOf(suit);
    Limb const left = kind == LimbKind::k_arm ? Limb::k_left_arm : Limb::k_left_leg;
    Limb const right = kind == LimbKind::k_arm ? Limb::k_right_arm : Limb::k_right_leg;
    int failures = 0;
    for (int n = 0; n < leaves_n && failures < 10; ++n) {
        LimitLeaf const& leaf = allowed[pick(rng)];
        LimbDirections const d{within(leaf.box.range[0]), within(leaf.box.range[1]),
                               within(leaf.box.range[2]), within(leaf.box.range[3])};
        for (int t = 0; t < 3; ++t) {
            BodyMotion const m{.torso_pitch = within(table.torso_pitch) * k_deg,
                               .head_pitch = within(table.head_pitch) * k_deg};
            SkeletonPose pose = torsoSkeletonPose(state, aimDirFromYawPitch(0.3, 0.0), m);
            pose = withLimb(suit, pose, left, d);
            pose = withLimb(suit, pose, right, d);
            // A random hand (foot) orientation: the table holds the end in a ball about the
            // wrist (ankle) for every orientation.
            for (Limb const limb : {left, right}) {
                BoneFrame& end = pose.bones[toUnderlying(limbBones(limb).end)];
                Vec3<double> const axis =
                    normalized(Vec3<double>{unit(rng) - 0.5, unit(rng) - 0.5, unit(rng) - 0.5});
                double const angle = std::numbers::pi * (2.0 * unit(rng) - 1.0);
                auto const turn = [&](Vec3<double> const& v) {
                    return v * std::cos(angle) + cross(axis, v) * std::sin(angle) +
                           axis * (dot(axis, v) * (1.0 - std::cos(angle)));
                };
                end.right = turn(end.right);
                end.forward = turn(end.forward);
                end.up = turn(end.up);
            }
            std::vector<PartOverlap> const overlaps =
                bodySelfOverlaps(state, pose, BodyLayer::k_core, 2.0);
            if (overlaps.empty()) continue;
            BodyPartPoses const parts = bodyPartPosesOn(state, pose, BodyLayer::k_core);
            for (PartOverlap const& o : overlaps) {
                BodyPartPose const& a = parts.parts[o.first];
                BodyPartPose const& b = parts.parts[o.second];
                if (isTrunk(a) == isTrunk(b)) continue;  // trunk-trunk or limb-limb
                ++failures;
                ADD_FAILURE() << suit::name(suit) << " kind " << static_cast<int>(kind) << " leaf "
                              << leaf.index << " d (" << d.theta_u << ", " << d.alpha_u << ", "
                              << d.theta_v << ", " << d.alpha_v << ") torso "
                              << m.torso_pitch / k_deg << " head " << m.head_pitch / k_deg
                              << ": parts kind " << static_cast<int>(a.kind) << " side "
                              << static_cast<int>(a.side) << " and kind "
                              << static_cast<int>(b.kind) << " side " << static_cast<int>(b.side)
                              << " depth " << o.depth_mm << " mm";
                break;
            }
        }
    }
}

// 20,000 random allowed leaves per suit and limb kind, one pose each at three trunk angle pairs,
// in 10 chunks of 2,000 (each its own seed) so the shards share the work.
constexpr int k_rigor_chunks = 10;
constexpr int k_rigor_leaves_per_chunk = 20'000 / k_rigor_chunks;

class JointLimitsRigorTest : public ::testing::TestWithParam<std::tuple<int, int, int>> {};

TEST_P(JointLimitsRigorTest, NoLimbPartOverlapsANonAdjacentTrunkPartInsideAllowedLeaves) {
    auto const [suit_i, kind_i, chunk] = GetParam();
    rigorFor(k_suits[static_cast<std::size_t>(suit_i)], static_cast<LimbKind>(kind_i),
             k_rigor_leaves_per_chunk,
             static_cast<std::uint32_t>(1000 * suit_i + 100 * kind_i + chunk + 1));
}

INSTANTIATE_TEST_SUITE_P(AllSuitsAndKinds, JointLimitsRigorTest,
                         ::testing::Combine(::testing::Range(0, 3), ::testing::Range(0, 2),
                                            ::testing::Range(0, k_rigor_chunks)));

}  // namespace
}  // namespace unbound
