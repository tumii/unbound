/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Test contract, the table: the node encoding, parseJointLimitTable and
// serializeJointLimitTable (round trip on a hand-built table and on each baked table, every
// documented rejection), limitRootBox, limitChildBox and limitLeaves, limbAllowed on a hand-built
// two-level tree, withinJointLimits, and clampToJointLimits (A6) on hand-built trees.
#include "src/unbound/animation/joint_limits.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <numbers>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/joint_angles.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_deg = std::numbers::pi / 180.0;
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<Limb, 4> k_limbs = {Limb::k_left_arm, Limb::k_right_arm, Limb::k_left_leg,
                                         Limb::k_right_leg};

constexpr LimitNodeState k_b = LimitNodeState::k_blocked;
constexpr LimitNodeState k_a = LimitNodeState::k_allowed;
constexpr LimitNodeState k_s = LimitNodeState::k_split;

double cyclicGap(double a, double b) {
    double d = std::fmod(a - b, 360.0);
    if (d < 0.0) d += 360.0;
    return std::min(d, 360.0 - d);
}

// --- hand-built trees ---

// One root per cell of a `theta_u` x `alpha_u` x full `v` grid, every root `state`.
LimbLimitTree uniformTree(AngleRange theta_u, AngleRange alpha_u, LimitNodeState state,
                          double roll_rest) {
    return LimbLimitTree{
        .theta_u = theta_u,
        .alpha_u = alpha_u,
        .root_counts = {1, 1, 1, 1},
        .root_cell_deg = {theta_u.max - theta_u.min, alpha_u.max - alpha_u.min, 180.0, 360.0},
        .max_depth = 0,
        .nodes = {limitNode(state, 0)},
        .roll_rest = roll_rest};
}

// The two-level arm tree of the tests: `theta_u` [0, 30] in three roots of 10 (allowed, blocked,
// split), `alpha_u` [0, 20] one cell, the full `v` sphere one cell. Root 2's 16 children (index
// 3 + c) are allowed iff bit 3 (the upper `alpha_v` half, [0, 180]) of `c` is clear.
LimbLimitTree twoLevelTree() {
    LimbLimitTree t{.theta_u = {0.0, 30.0},
                    .alpha_u = {0.0, 20.0},
                    .root_counts = {3, 1, 1, 1},
                    .root_cell_deg = {10.0, 20.0, 180.0, 360.0},
                    .max_depth = 1,
                    .nodes = {limitNode(k_a, 0), limitNode(k_b, 0), limitNode(k_s, 3)},
                    .roll_rest = 12.5};
    for (std::uint32_t c = 0; c < k_limit_child_count; ++c) {
        t.nodes.push_back(limitNode((c & 8U) == 0 ? k_a : k_b, 0));
    }
    return t;
}

JointLimitTable handTable() {
    return JointLimitTable{
        .suit = suit::SuitType::k_medium,
        .arm = twoLevelTree(),
        .leg = uniformTree({45.0, 120.0}, {-30.0, 120.0}, k_a, -3.0),
        .torso_pitch = k_torso_pitch_range,
        .head_pitch = k_head_pitch_range,
    };
}

// The offset of arm node `i` in the serialized hand table (layout of parseJointLimitTable):
// header 8, the arm's domain 32, root counts 8, cell sizes 32, max depth 1, node count 4.
constexpr std::size_t k_arm_depth_offset = 8 + 32 + 8 + 32;
constexpr std::size_t k_arm_nodes_offset = k_arm_depth_offset + 1 + 4;

void putU32(std::vector<std::byte>& bytes, std::size_t at, std::uint32_t v) {
    for (std::size_t i = 0; i < 4; ++i)
        bytes[at + i] = static_cast<std::byte>((v >> (8 * i)) & 255U);
}

void putF64(std::vector<std::byte>& bytes, std::size_t at, double v) {
    std::uint64_t u = 0;
    std::memcpy(&u, &v, sizeof u);
    for (std::size_t i = 0; i < 8; ++i)
        bytes[at + i] = static_cast<std::byte>((u >> (8 * i)) & 255U);
}

std::optional<JointLimitTable> parse(std::vector<std::byte> const& bytes) {
    return parseJointLimitTable(std::span<std::byte const>(bytes));
}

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

// --- encoding ---

TEST(LimitNodeTest, EncodesStateAndFirstChildAndDecodesThemBack) {
    for (LimitNodeState const s : {k_b, k_a, k_s}) {
        for (std::uint32_t const child : {0U, 1U, 17U, (1U << 30U) - 1U}) {
            std::uint32_t const n = limitNode(s, child);
            EXPECT_EQ(limitNodeState(n), s);
            EXPECT_EQ(limitNodeStateBits(n), static_cast<std::uint32_t>(s));
            EXPECT_EQ(limitNodeFirstChild(n), child);
        }
    }
    EXPECT_EQ(limitNodeStateBits(3U), 3U);
}

TEST(LimbKindTest, ArmsAndLegsMapToTheirDomainTreeAndRollThreshold) {
    EXPECT_EQ(limbKind(Limb::k_left_arm), LimbKind::k_arm);
    EXPECT_EQ(limbKind(Limb::k_right_arm), LimbKind::k_arm);
    EXPECT_EQ(limbKind(Limb::k_left_leg), LimbKind::k_leg);
    EXPECT_EQ(limbKind(Limb::k_right_leg), LimbKind::k_leg);
    EXPECT_EQ(&limbDomain(LimbKind::k_arm), &k_arm_domain);
    EXPECT_EQ(&limbDomain(LimbKind::k_leg), &k_leg_domain);
    EXPECT_EQ(rollRuleMinBend(LimbKind::k_arm), k_roll_rule_min_bend);
    EXPECT_EQ(rollRuleMinBend(LimbKind::k_leg), k_leg_roll_rule_min_bend);
    JointLimitTable const t = handTable();
    EXPECT_EQ(&limbTree(t, LimbKind::k_arm), &t.arm);
    EXPECT_EQ(&limbTree(t, LimbKind::k_leg), &t.leg);
}

// --- parse / serialize ---

TEST(JointLimitTableFileTest, AHandBuiltTableRoundTrips) {
    JointLimitTable const t = handTable();
    std::vector<std::byte> const bytes = serializeJointLimitTable(t);
    std::optional<JointLimitTable> const back = parse(bytes);
    ASSERT_TRUE(back.has_value());
    EXPECT_EQ(*back, t);
    EXPECT_EQ(serializeJointLimitTable(*back), bytes);
}

TEST(JointLimitTableFileTest, TheHeaderIsMagicSuitAndThreeZeroBytes) {
    std::vector<std::byte> const bytes = serializeJointLimitTable(handTable());
    ASSERT_GE(bytes.size(), 8u);
    EXPECT_EQ(static_cast<char>(bytes[0]), 'U');
    EXPECT_EQ(static_cast<char>(bytes[1]), 'B');
    EXPECT_EQ(static_cast<char>(bytes[2]), 'J');
    EXPECT_EQ(static_cast<char>(bytes[3]), 'L');
    EXPECT_EQ(static_cast<std::uint8_t>(bytes[4]), toUnderlying(suit::SuitType::k_medium));
    EXPECT_EQ(bytes[5], std::byte{0});
    EXPECT_EQ(bytes[6], std::byte{0});
    EXPECT_EQ(bytes[7], std::byte{0});
}

TEST(JointLimitTableFileTest, EachBakedTableRoundTripsAndIsBuiltForItsSuit) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::vector<std::byte> const bytes = readBaked(suit);
        std::optional<JointLimitTable> const t = parse(bytes);
        ASSERT_TRUE(t.has_value());
        EXPECT_EQ(serializeJointLimitTable(*t), bytes);
        EXPECT_EQ(t->suit, suit);
        EXPECT_EQ(t->torso_pitch, k_torso_pitch_range);
        EXPECT_EQ(t->head_pitch, k_head_pitch_range);
        for (LimbKind const kind : {LimbKind::k_arm, LimbKind::k_leg}) {
            LimbLimitTree const& tree = limbTree(*t, kind);
            EXPECT_EQ(tree.theta_u, limbDomain(kind).theta_u);
            EXPECT_EQ(tree.alpha_u, limbDomain(kind).alpha_u);
            EXPECT_EQ(tree.max_depth, k_max_depth);
            EXPECT_TRUE(std::isfinite(tree.roll_rest));
        }
    }
}

struct Corruption {
    char const* what;
    void (*apply)(std::vector<std::byte>&);
};

TEST(JointLimitTableFileTest, RejectsEveryDocumentedMalformation) {
    std::vector<Corruption> const corruptions = {
        {"wrong magic", [](std::vector<std::byte>& b) { b[0] = std::byte{'X'}; }},
        {"unknown suit",
         [](std::vector<std::byte>& b) {
             b[4] = static_cast<std::byte>(toUnderlying(suit::SuitType::k_count));
         }},
        {"nonzero reserved byte", [](std::vector<std::byte>& b) { b[6] = std::byte{1}; }},
        {"truncated by one byte", [](std::vector<std::byte>& b) { b.pop_back(); }},
        {"one extra byte", [](std::vector<std::byte>& b) { b.push_back(std::byte{0}); }},
        {"max depth 9", [](std::vector<std::byte>& b) { b[k_arm_depth_offset] = std::byte{9}; }},
        {"max depth 0 under a split root",
         [](std::vector<std::byte>& b) { b[k_arm_depth_offset] = std::byte{0}; }},
        {"state 3", [](std::vector<std::byte>& b) { putU32(b, k_arm_nodes_offset, 3U); }},
        {"child index past the end",
         [](std::vector<std::byte>& b) { putU32(b, k_arm_nodes_offset + 8, limitNode(k_s, 4)); }},
        {"child index pointing backward",
         [](std::vector<std::byte>& b) { putU32(b, k_arm_nodes_offset + 8, limitNode(k_s, 1)); }},
        {"child index on an allowed node",
         [](std::vector<std::byte>& b) { putU32(b, k_arm_nodes_offset, limitNode(k_a, 3)); }},
        {"child index on a blocked node",
         [](std::vector<std::byte>& b) { putU32(b, k_arm_nodes_offset + 4, limitNode(k_b, 3)); }},
        {"non-finite theta_u",
         [](std::vector<std::byte>& b) { putF64(b, 8, std::numeric_limits<double>::quiet_NaN()); }},
        {"theta_u min >= max", [](std::vector<std::byte>& b) { putF64(b, 8, 30.0); }},
        {"theta_u above 180", [](std::vector<std::byte>& b) { putF64(b, 16, 190.0); }},
        {"zero root count",
         [](std::vector<std::byte>& b) {
             b[40] = std::byte{0};
             b[41] = std::byte{0};
         }},
        {"cell size times count off the domain",
         [](std::vector<std::byte>& b) { putF64(b, 48, 11.0); }},
        {"non-positive cell size", [](std::vector<std::byte>& b) { putF64(b, 56, -20.0); }},
        {"v cell size off the sphere", [](std::vector<std::byte>& b) { putF64(b, 64, 90.0); }},
        {"trunk range min > max",
         [](std::vector<std::byte>& b) {
             // The trailer: torso min, max, head min, max, arm roll, leg roll.
             putF64(b, b.size() - 48, 50.0);
         }},
        {"non-finite roll",
         [](std::vector<std::byte>& b) {
             putF64(b, b.size() - 8, std::numeric_limits<double>::infinity());
         }},
    };
    std::vector<std::byte> const good = serializeJointLimitTable(handTable());
    ASSERT_TRUE(parse(good).has_value());
    for (Corruption const& c : corruptions) {
        std::vector<std::byte> bytes = good;
        c.apply(bytes);
        EXPECT_FALSE(parse(bytes).has_value()) << c.what;
    }
}

TEST(JointLimitTableFileTest, RejectsFewerNodesThanRoots) {
    JointLimitTable t = handTable();
    t.leg.root_counts = {1, 1, 1, 2};
    t.leg.root_cell_deg[3] = 180.0;
    EXPECT_FALSE(parse(serializeJointLimitTable(t)).has_value());
}

TEST(JointLimitTableFileTest, RejectsAnAlphaUDomainWiderThan360) {
    JointLimitTable t = handTable();
    t.leg = uniformTree({45.0, 120.0}, {-100.0, 270.0}, k_a, 0.0);
    EXPECT_FALSE(parse(serializeJointLimitTable(t)).has_value());
}

TEST(JointLimitTableFileTest, RejectsASplitBelowTheDeclaredDepth) {
    // A child of root 2 split again in a depth-1 tree.
    JointLimitTable t = handTable();
    t.arm.nodes[3] = limitNode(k_s, 19);
    for (std::uint32_t c = 0; c < k_limit_child_count; ++c)
        t.arm.nodes.push_back(limitNode(k_a, 0));
    EXPECT_FALSE(parse(serializeJointLimitTable(t)).has_value());
    t.arm.max_depth = 2;
    EXPECT_TRUE(parse(serializeJointLimitTable(t)).has_value());
}

TEST(JointLimitTableFileTest, NoPrefixOfAGoodTableParsesAndNoneCrashes) {
    std::vector<std::byte> const good = serializeJointLimitTable(handTable());
    for (std::size_t n = 0; n < good.size(); ++n) {
        std::vector<std::byte> const prefix(good.begin(), good.begin() + static_cast<long>(n));
        EXPECT_FALSE(parse(prefix).has_value()) << n;
    }
}

// --- boxes and leaves ---

TEST(LimitBoxTest, RootBoxesAreRowMajorWithThetaUSlowest) {
    LimbLimitTree t = twoLevelTree();
    t.root_counts = {3, 2, 1, 2};
    t.root_cell_deg = {10.0, 10.0, 180.0, 180.0};
    // Root 7: indices (i0, i1, i2, i3) = (1, 1, 0, 1).
    LimitNodeBox const b = limitRootBox(t, 7);
    EXPECT_EQ(b.range[0], (AngleRange{10.0, 20.0}));
    EXPECT_EQ(b.range[1], (AngleRange{10.0, 20.0}));
    EXPECT_EQ(b.range[2], (AngleRange{0.0, 180.0}));
    EXPECT_EQ(b.range[3], (AngleRange{0.0, 180.0}));
    LimitNodeBox const first = limitRootBox(t, 0);
    EXPECT_EQ(first.range[0], (AngleRange{0.0, 10.0}));
    EXPECT_EQ(first.range[3], (AngleRange{-180.0, 0.0}));
}

TEST(LimitBoxTest, ChildBoxBitKTakesTheUpperHalfOfDimensionK) {
    LimitNodeBox const box{{AngleRange{20.0, 30.0}, AngleRange{0.0, 20.0}, AngleRange{0.0, 180.0},
                            AngleRange{-180.0, 180.0}}};
    for (std::uint32_t c = 0; c < k_limit_child_count; ++c) {
        LimitNodeBox const child = limitChildBox(box, c);
        for (std::size_t k = 0; k < 4; ++k) {
            double const mid = box.range[k].min + 0.5 * (box.range[k].max - box.range[k].min);
            AngleRange const expected = ((c >> k) & 1U) != 0 ? AngleRange{mid, box.range[k].max}
                                                             : AngleRange{box.range[k].min, mid};
            EXPECT_EQ(child.range[k], expected) << c << " " << k;
        }
    }
}

TEST(LimitLeavesTest, WalksRootsInOrderAndChildrenDepthFirst) {
    LimbLimitTree const t = twoLevelTree();
    std::vector<LimitLeaf> const leaves = limitLeaves(t);
    ASSERT_EQ(leaves.size(), 2u + k_limit_child_count);
    EXPECT_EQ(leaves[0].index, 0u);
    EXPECT_EQ(leaves[0].state, k_a);
    EXPECT_EQ(leaves[0].depth, 0);
    EXPECT_EQ(leaves[0].box, limitRootBox(t, 0));
    EXPECT_EQ(leaves[1].index, 1u);
    EXPECT_EQ(leaves[1].state, k_b);
    for (std::uint32_t c = 0; c < k_limit_child_count; ++c) {
        LimitLeaf const& l = leaves[2 + c];
        EXPECT_EQ(l.index, 3u + c);
        EXPECT_EQ(l.depth, 1);
        EXPECT_EQ(l.state, (c & 8U) == 0 ? k_a : k_b);
        EXPECT_EQ(l.box, limitChildBox(limitRootBox(t, 2), c));
    }
}

// --- limbAllowed ---

LimbDirections dirs(double tu, double au, double tv, double av) { return {tu, au, tv, av}; }

TEST(LimbAllowedTest, InsideAnAllowedRootABlockedRootAndEachKindOfChild) {
    LimbLimitTree const t = twoLevelTree();
    EXPECT_TRUE(limbAllowed(t, dirs(5.0, 10.0, 90.0, 100.0)));
    EXPECT_FALSE(limbAllowed(t, dirs(15.0, 10.0, 90.0, -100.0)));
    EXPECT_TRUE(limbAllowed(t, dirs(25.0, 10.0, 90.0, -100.0)));  // lower alpha_v child
    EXPECT_FALSE(limbAllowed(t, dirs(25.0, 10.0, 90.0, 100.0)));  // upper alpha_v child
    EXPECT_TRUE(limbAllowed(t, dirs(21.0, 19.0, 170.0, -1.0)));
    EXPECT_FALSE(limbAllowed(t, dirs(29.0, 1.0, 10.0, 1.0)));
}

TEST(LimbAllowedTest, ACellBoundaryBelongsToTheUpperCell) {
    LimbLimitTree const t = twoLevelTree();
    EXPECT_FALSE(limbAllowed(t, dirs(10.0, 10.0, 90.0, -100.0)));  // root 1, not root 0
    EXPECT_TRUE(limbAllowed(t, dirs(20.0, 10.0, 90.0, -100.0)));   // root 2, not root 1
    EXPECT_FALSE(limbAllowed(t, dirs(25.0, 10.0, 90.0, 0.0)));     // the upper alpha_v child
    EXPECT_TRUE(limbAllowed(t, dirs(25.0, 10.0, 90.0, -1e-9)));
}

TEST(LimbAllowedTest, TheDomainsUpperEndIsIncludedAndOutsideIsFalse) {
    LimbLimitTree const t = twoLevelTree();
    EXPECT_TRUE(limbAllowed(t, dirs(30.0, 10.0, 90.0, -100.0)));
    EXPECT_TRUE(limbAllowed(t, dirs(25.0, 20.0, 180.0, -100.0)));
    EXPECT_FALSE(limbAllowed(t, dirs(30.001, 10.0, 90.0, -100.0)));
    EXPECT_FALSE(limbAllowed(t, dirs(5.0, 20.001, 90.0, 100.0)));
    EXPECT_FALSE(limbAllowed(t, dirs(5.0, 10.0, 180.001, 100.0)));
    EXPECT_FALSE(limbAllowed(t, dirs(5.0, 10.0, -0.001, 100.0)));
    EXPECT_FALSE(limbAllowed(t, dirs(5.0, 10.0, 90.0, std::nan(""))));
    EXPECT_FALSE(limbAllowed(t, dirs(std::numeric_limits<double>::infinity(), 10.0, 90.0, 0.0)));
}

TEST(LimbAllowedTest, AzimuthsWrapModulo360) {
    LimbLimitTree const t = twoLevelTree();
    // alpha_v 190 is -170 (lower half, allowed); 170 is the upper half (blocked).
    EXPECT_TRUE(limbAllowed(t, dirs(25.0, 10.0, 90.0, 190.0)));
    EXPECT_FALSE(limbAllowed(t, dirs(25.0, 10.0, 90.0, 170.0)));
    EXPECT_EQ(limbAllowed(t, dirs(25.0, 10.0, 90.0, 190.0)),
              limbAllowed(t, dirs(25.0, 10.0, 90.0, -170.0)));
    // alpha_u -350 is 10, inside [0, 20].
    EXPECT_TRUE(limbAllowed(t, dirs(5.0, -350.0, 90.0, 0.0)));
}

// --- poses for withinJointLimits and clampToJointLimits ---

PlayerState stateOf(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{400 * mm, 900 * mm, -100 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.grounded = true;
    return state;
}

SkeletonPose trunkPose(suit::SuitType suit, double torso_deg, double head_deg) {
    return torsoSkeletonPose(stateOf(suit), aimDirFromYawPitch(0.6, 0.0),
                             BodyMotion{.torso_pitch = torso_deg * k_deg,
                                        .head_pitch = head_deg * k_deg,
                                        .neck_pitch = lookNeckPitch(head_deg * k_deg)});
}

// `pose` with `limb`'s elbow and wrist (knee and ankle) moved to directions `d`.
SkeletonPose withLimb(suit::SuitType suit, SkeletonPose pose, Limb limb, LimbDirections const& d) {
    LimbBones const b = limbBones(limb);
    std::array<Vec3<Length>, 2> const j =
        limbJointsFrom(suit, limb, pose.bones[toUnderlying(b.parent)], d);
    pose.bones[toUnderlying(b.second)].origin = j[0];
    pose.bones[toUnderlying(b.end)].origin = j[1];
    return pose;
}

Vec3<double> rotatedAbout(Vec3<double> const& v, Vec3<double> const& axis, double angle) {
    return v * std::cos(angle) + cross(axis, v) * std::sin(angle) +
           axis * (dot(axis, v) * (1.0 - std::cos(angle)));
}

bool sameBone(BoneFrame const& a, BoneFrame const& b) {
    auto const eq = [](Vec3<double> const& x, Vec3<double> const& y) {
        return x.x == y.x && x.y == y.y && x.z == y.z;
    };
    return a.origin.x == b.origin.x && a.origin.y == b.origin.y && a.origin.z == b.origin.z &&
           eq(a.right, b.right) && eq(a.forward, b.forward) && eq(a.up, b.up);
}

bool samePose(SkeletonPose const& a, SkeletonPose const& b) {
    for (std::size_t i = 0; i < k_bone_count; ++i) {
        if (!sameBone(a.bones[i], b.bones[i])) return false;
    }
    return true;
}

// A table that admits every limb direction.
JointLimitTable openTable(suit::SuitType suit) {
    return JointLimitTable{.suit = suit,
                           .arm = uniformTree({0.0, 180.0}, {-180.0, 180.0}, k_a, 0.0),
                           .leg = uniformTree({0.0, 180.0}, {-180.0, 180.0}, k_a, 0.0),
                           .torso_pitch = k_torso_pitch_range,
                           .head_pitch = k_head_pitch_range};
}

// --- withinJointLimits ---

TEST(WithinJointLimitsTest, TrunkAnglesOneDegreeOutOfRangeFailTheTrunkOnly) {
    suit::SuitType const suit = suit::SuitType::k_light;
    JointLimitTable const t = openTable(suit);
    double const tmid = 0.5 * (k_torso_pitch_range.min + k_torso_pitch_range.max);
    double const hmid = 0.5 * (k_head_pitch_range.min + k_head_pitch_range.max);
    JointLimitCheck const in = withinJointLimits(t, trunkPose(suit, tmid, hmid));
    EXPECT_TRUE(in.trunk_ok);
    EXPECT_TRUE(in.all_ok);
    for (auto const& [torso, head] : {std::array{k_torso_pitch_range.max + 1.0, hmid},
                                      std::array{k_torso_pitch_range.min - 1.0, hmid},
                                      std::array{tmid, k_head_pitch_range.max + 1.0},
                                      std::array{tmid, k_head_pitch_range.min - 1.0}}) {
        JointLimitCheck const c = withinJointLimits(t, trunkPose(suit, torso, head));
        EXPECT_FALSE(c.trunk_ok) << torso << " " << head;
        EXPECT_FALSE(c.all_ok);
        for (bool const ok : c.limb_ok) EXPECT_TRUE(ok);
    }
    for (auto const& [torso, head] :
         {std::array{k_torso_pitch_range.max - 0.01, k_head_pitch_range.min + 0.01},
          std::array{k_torso_pitch_range.min + 0.01, k_head_pitch_range.max - 0.01}}) {
        EXPECT_TRUE(withinJointLimits(t, trunkPose(suit, torso, head)).trunk_ok);
    }
}

TEST(WithinJointLimitsTest, AnInconsistentTrunkFails) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    SkeletonPose pose = trunkPose(suit, 0.0, 0.0);
    BoneFrame& head = pose.bones[toUnderlying(Bone::k_head)];
    Vec3<double> const axis = head.up;
    head.right = rotatedAbout(head.right, axis, 0.2);
    head.forward = rotatedAbout(head.forward, axis, 0.2);
    JointLimitCheck const c = withinJointLimits(openTable(suit), pose);
    EXPECT_FALSE(c.trunk_ok);
    EXPECT_FALSE(c.all_ok);
}

TEST(WithinJointLimitsTest, ABlockedLimbFailsOnlyAtItsIndex) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    // Arm tree: theta_u [0, 90) allowed, [90, 180] blocked; legs open.
    JointLimitTable t = openTable(suit);
    t.arm.root_counts = {2, 1, 1, 1};
    t.arm.root_cell_deg[0] = 90.0;
    t.arm.nodes = {limitNode(k_a, 0), limitNode(k_b, 0)};
    SkeletonPose pose = trunkPose(suit, 0.0, 0.0);
    pose = withLimb(suit, pose, Limb::k_left_arm, dirs(60.0, 10.0, 90.0, 90.0));
    pose = withLimb(suit, pose, Limb::k_right_arm, dirs(120.0, 10.0, 90.0, 90.0));
    JointLimitCheck const c = withinJointLimits(t, pose);
    EXPECT_TRUE(c.trunk_ok);
    EXPECT_TRUE(c.limb_ok[toUnderlying(Limb::k_left_arm)]);
    EXPECT_FALSE(c.limb_ok[toUnderlying(Limb::k_right_arm)]);
    EXPECT_TRUE(c.limb_ok[toUnderlying(Limb::k_left_leg)]);
    EXPECT_TRUE(c.limb_ok[toUnderlying(Limb::k_right_leg)]);
    EXPECT_FALSE(c.all_ok);

    pose = withLimb(suit, pose, Limb::k_left_arm, dirs(120.0, 10.0, 90.0, 90.0));
    pose = withLimb(suit, pose, Limb::k_right_arm, dirs(60.0, 10.0, 90.0, 90.0));
    JointLimitCheck const swapped = withinJointLimits(t, pose);
    EXPECT_FALSE(swapped.limb_ok[toUnderlying(Limb::k_left_arm)]);
    EXPECT_TRUE(swapped.limb_ok[toUnderlying(Limb::k_right_arm)]);
}

// --- clampToJointLimits ---

// The arm directions of `pose` for `limb`.
LimbDirections directionsOf(suit::SuitType suit, SkeletonPose const& pose, Limb limb) {
    return jointAngles(suit, pose).limbs[toUnderlying(limb)];
}

TEST(ClampToJointLimitsTest, AnAllowedPoseIsReturnedBitForBit) {
    suit::SuitType const suit = suit::SuitType::k_light;
    SkeletonPose const pose = trunkPose(suit, 5.0, -20.0);
    EXPECT_TRUE(samePose(clampToJointLimits(openTable(suit), pose), pose));
}

// The tie rule (lower index) cannot be reached through a pose: the extracted coordinates carry
// rounding, so an exact tie never survives the joints. This pins the nearest leaf on either side.
TEST(ClampToJointLimitsTest, AMovedLimbGoesToTheNearestAllowedLeafInsetFromItsBox) {
    // Arm tree: theta_u [0, 30] in roots allowed [0, 10], blocked [10, 20], allowed [20, 30].
    suit::SuitType const suit = suit::SuitType::k_medium;
    JointLimitTable t = openTable(suit);
    t.arm = LimbLimitTree{.theta_u = {0.0, 30.0},
                          .alpha_u = {-180.0, 180.0},
                          .root_counts = {3, 1, 1, 1},
                          .root_cell_deg = {10.0, 360.0, 180.0, 360.0},
                          .max_depth = 0,
                          .nodes = {limitNode(k_a, 0), limitNode(k_b, 0), limitNode(k_a, 0)},
                          .roll_rest = 0.0};
    SkeletonPose pose = trunkPose(suit, 0.0, 0.0);
    pose = withLimb(suit, pose, Limb::k_left_arm, dirs(14.0, 30.0, 90.0, 90.0));
    pose = withLimb(suit, pose, Limb::k_right_arm, dirs(16.0, 30.0, 90.0, 90.0));
    SkeletonPose const out = clampToJointLimits(t, pose);
    LimbDirections const left = directionsOf(suit, out, Limb::k_left_arm);
    LimbDirections const right = directionsOf(suit, out, Limb::k_right_arm);
    EXPECT_NEAR(left.theta_u, 10.0 - k_clamp_inset_deg, 1e-6);
    EXPECT_NEAR(right.theta_u, 20.0 + k_clamp_inset_deg, 1e-6);
    // The other coordinates lie inside the leaf already and are kept.
    EXPECT_NEAR(left.alpha_u, 30.0, 1e-6);
    EXPECT_NEAR(left.theta_v, 90.0, 1e-6);
    EXPECT_NEAR(left.alpha_v, 90.0, 1e-6);
    EXPECT_TRUE(withinJointLimits(t, out).all_ok);
}

TEST(ClampToJointLimitsTest, TheAlphaVGapIsTakenTheShortWayRound) {
    // Arm tree: alpha_v in four roots of 90: [-180, -90] allowed, [-90, 0] allowed, [0, 90]
    // blocked, [90, 180] blocked. From 170 the nearest allowed leaf is [-180, -90] across the
    // wrap (10 degrees), not [-90, 0] (90 degrees).
    suit::SuitType const suit = suit::SuitType::k_heavy;
    JointLimitTable t = openTable(suit);
    t.arm = LimbLimitTree{
        .theta_u = {0.0, 180.0},
        .alpha_u = {-180.0, 180.0},
        .root_counts = {1, 1, 1, 4},
        .root_cell_deg = {180.0, 360.0, 180.0, 90.0},
        .max_depth = 0,
        .nodes = {limitNode(k_a, 0), limitNode(k_a, 0), limitNode(k_b, 0), limitNode(k_b, 0)},
        .roll_rest = 0.0};
    SkeletonPose pose = trunkPose(suit, 0.0, 0.0);
    pose = withLimb(suit, pose, Limb::k_right_arm, dirs(80.0, 20.0, 90.0, 170.0));
    pose = withLimb(suit, pose, Limb::k_left_arm, dirs(80.0, 20.0, 90.0, -45.0));
    SkeletonPose const out = clampToJointLimits(t, pose);
    LimbDirections const right = directionsOf(suit, out, Limb::k_right_arm);
    EXPECT_NEAR(cyclicGap(right.alpha_v, -180.0 + k_clamp_inset_deg), 0.0, 1e-6);
    EXPECT_NEAR(right.theta_u, 80.0, 1e-6);
    EXPECT_NEAR(right.theta_v, 90.0, 1e-6);
    EXPECT_TRUE(withinJointLimits(t, out).all_ok);
}

TEST(ClampToJointLimitsTest, AnAlphaUPastEitherEndOfAPartialDomainGoesToTheNearerEnd) {
    // One allowed root over alpha_u [-60, 200] (the arm domain's width, 100 degrees short of the
    // circle). 230 is 30 past the upper end and 70 short of the lower one the short way round;
    // -90 is 30 past the lower end and 70 short of the upper one.
    suit::SuitType const suit = suit::SuitType::k_light;
    JointLimitTable t = openTable(suit);
    t.arm = uniformTree({0.0, 180.0}, {-60.0, 200.0}, k_a, 0.0);
    SkeletonPose pose = trunkPose(suit, 0.0, 0.0);
    pose = withLimb(suit, pose, Limb::k_right_arm, dirs(80.0, 230.0, 90.0, 90.0));
    pose = withLimb(suit, pose, Limb::k_left_arm, dirs(80.0, -90.0, 90.0, 90.0));
    SkeletonPose const out = clampToJointLimits(t, pose);
    LimbDirections const right = directionsOf(suit, out, Limb::k_right_arm);
    LimbDirections const left = directionsOf(suit, out, Limb::k_left_arm);
    EXPECT_NEAR(cyclicGap(right.alpha_u, 200.0 - k_clamp_inset_deg), 0.0, 1e-6);
    EXPECT_NEAR(cyclicGap(left.alpha_u, -60.0 + k_clamp_inset_deg), 0.0, 1e-6);
    EXPECT_NEAR(right.theta_u, 80.0, 1e-6);
    EXPECT_NEAR(left.theta_u, 80.0, 1e-6);
    EXPECT_TRUE(withinJointLimits(t, out).all_ok);
}

TEST(ClampToJointLimitsTest, AnOutOfRangeTrunkIsClampedInsetAndTheArmsRideTheChest) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        JointLimitTable const t = openTable(suit);
        SkeletonPose const pose =
            trunkPose(suit, k_torso_pitch_range.max + 15.0, k_head_pitch_range.min - 20.0);
        SkeletonPose const out = clampToJointLimits(t, pose);
        JointAngles const before = jointAngles(suit, pose);
        JointAngles const after = jointAngles(suit, out);
        EXPECT_TRUE(after.trunk_consistent);
        EXPECT_NEAR(after.trunk.torso_pitch / k_deg, k_torso_pitch_range.max - k_clamp_inset_deg,
                    1e-6);
        EXPECT_NEAR(after.trunk.head_pitch / k_deg, k_head_pitch_range.min + k_clamp_inset_deg,
                    1e-6);
        EXPECT_TRUE(sameBone(out.bones[toUnderlying(Bone::k_pelvis)],
                             pose.bones[toUnderlying(Bone::k_pelvis)]));
        for (Limb const limb : k_limbs) {
            LimbDirections const& b = before.limbs[toUnderlying(limb)];
            LimbDirections const& a = after.limbs[toUnderlying(limb)];
            EXPECT_NEAR(a.theta_u, b.theta_u, 1e-9);
            EXPECT_LE(cyclicGap(a.alpha_u, b.alpha_u), 1e-9);
            EXPECT_NEAR(a.theta_v, b.theta_v, 1e-9);
            EXPECT_LE(cyclicGap(a.alpha_v, b.alpha_v), 1e-9);
        }
        for (Bone const leg : {Bone::k_left_thigh, Bone::k_left_shin, Bone::k_left_foot,
                               Bone::k_right_thigh, Bone::k_right_shin, Bone::k_right_foot}) {
            EXPECT_TRUE(sameBone(out.bones[toUnderlying(leg)], pose.bones[toUnderlying(leg)]));
        }
        EXPECT_TRUE(withinJointLimits(t, out).all_ok);
    }
}

TEST(ClampToJointLimitsTest, AnInconsistentTrunkIsRebuiltConsistent) {
    suit::SuitType const suit = suit::SuitType::k_light;
    SkeletonPose pose = trunkPose(suit, 3.0, 10.0);
    BoneFrame& head = pose.bones[toUnderlying(Bone::k_head)];
    Vec3<double> const axis = head.up;
    head.right = rotatedAbout(head.right, axis, 0.3);
    head.forward = rotatedAbout(head.forward, axis, 0.3);
    SkeletonPose const out = clampToJointLimits(openTable(suit), pose);
    JointLimitCheck const c = withinJointLimits(openTable(suit), out);
    EXPECT_TRUE(c.trunk_ok);
    EXPECT_TRUE(c.all_ok);
}

TEST(ClampToJointLimitsTest, ATreeWithoutAnAllowedLeafLeavesItsLimbsUnchanged) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    JointLimitTable t = openTable(suit);
    t.leg = uniformTree({0.0, 180.0}, {-180.0, 180.0}, k_b, 0.0);
    SkeletonPose const pose = trunkPose(suit, 2.0, 2.0);
    SkeletonPose const out = clampToJointLimits(t, pose);
    EXPECT_TRUE(samePose(out, pose));
}

// A6 on a hand-built tree with a pseudo-random pattern of allowed and blocked roots: every
// clamped pose is all_ok, allowed limbs and in-range trunks keep their bones bit for bit, and the
// clamp is idempotent.
JointLimitTable patchyTable(suit::SuitType suit) {
    auto const tree = [](std::uint32_t seed) {
        LimbLimitTree t{.theta_u = {0.0, 180.0},
                        .alpha_u = {-180.0, 180.0},
                        .root_counts = {3, 4, 3, 6},
                        .root_cell_deg = {60.0, 90.0, 60.0, 60.0},
                        .max_depth = 0,
                        .nodes = {},
                        .roll_rest = 0.0};
        std::mt19937 rng(seed);
        for (int i = 0; i < 3 * 4 * 3 * 6; ++i) {
            t.nodes.push_back(limitNode((rng() % 3U) == 0 ? k_a : k_b, 0));
        }
        return t;
    };
    return JointLimitTable{.suit = suit,
                           .arm = tree(11),
                           .leg = tree(29),
                           .torso_pitch = k_torso_pitch_range,
                           .head_pitch = k_head_pitch_range};
}

TEST(ClampToJointLimitsTest, RandomPosesClampToAllOkIdempotentlyAndKeepWhatIsAllowed) {
    std::mt19937 rng(20261005);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    auto const uniform = [&](double lo, double hi) { return lo + (hi - lo) * unit(rng); };
    int clamped_limbs = 0;
    int kept_limbs = 0;
    for (suit::SuitType const suit : k_suits) {
        JointLimitTable const t = patchyTable(suit);
        for (int n = 0; n < 60; ++n) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pose " << n);
            SkeletonPose pose = trunkPose(suit, uniform(-30.0, 30.0), uniform(-80.0, 80.0));
            for (Limb const limb : k_limbs) {
                pose = withLimb(suit, pose, limb,
                                dirs(uniform(1.0, 179.0), uniform(-180.0, 180.0),
                                     uniform(1.0, 179.0), uniform(-180.0, 180.0)));
            }
            JointLimitCheck const before = withinJointLimits(t, pose);
            SkeletonPose const out = clampToJointLimits(t, pose);
            JointLimitCheck const after = withinJointLimits(t, out);
            EXPECT_TRUE(after.all_ok);
            EXPECT_TRUE(samePose(clampToJointLimits(t, out), out));
            if (before.trunk_ok) {
                for (Bone const b :
                     {Bone::k_pelvis, Bone::k_abdomen, Bone::k_chest, Bone::k_neck, Bone::k_head}) {
                    EXPECT_TRUE(sameBone(out.bones[toUnderlying(b)], pose.bones[toUnderlying(b)]));
                }
                for (Limb const limb : k_limbs) {
                    if (!before.limb_ok[toUnderlying(limb)]) {
                        ++clamped_limbs;
                        continue;
                    }
                    ++kept_limbs;
                    LimbBones const lb = limbBones(limb);
                    for (Bone const b : {lb.first, lb.second, lb.end}) {
                        EXPECT_TRUE(
                            sameBone(out.bones[toUnderlying(b)], pose.bones[toUnderlying(b)]));
                    }
                }
            }
        }
    }
    // Both classes were exercised.
    EXPECT_GT(clamped_limbs, 0);
    EXPECT_GT(kept_limbs, 0);
}

// --- rollReference, limbWithinAnatomy, withinAnatomy ---

TEST(RollReferenceTest, ReturnsTheConstantsWhoseAntipodesLieOutsideTheAlphaUDomain) {
    EXPECT_EQ(rollReference(LimbKind::k_arm), k_arm_roll_reference);
    EXPECT_EQ(rollReference(LimbKind::k_leg), k_leg_roll_reference);
    for (LimbKind const kind : {LimbKind::k_arm, LimbKind::k_leg}) {
        SphericalDirection const r = rollReference(kind);
        EXPECT_EQ(r.theta, 90.0);
        double const antipode = r.alpha - 180.0;
        AngleRange const a = limbDomain(kind).alpha_u;
        EXPECT_TRUE(antipode < a.min && antipode + 360.0 > a.max);
    }
}

// A sagittal limb: `u` at azimuth `alpha_u`, `v` at `alpha_u + bend` (toward forward for an arm)
// or `alpha_u - bend` (a knee bending backward).
LimbDirections sagittal(LimbKind kind, double alpha_u, double bend) {
    double const av = kind == LimbKind::k_arm ? alpha_u + bend : alpha_u - bend;
    double const wrapped = av - (360.0 * std::floor((av + 180.0) / 360.0));
    return LimbDirections{90.0, alpha_u, 90.0, wrapped};
}

TEST(LimbWithinAnatomyTest, RaisedArmsAndFlexedLegsWithSagittalBendsAreAnatomical) {
    for (suit::SuitType const suit : k_suits) {
        std::optional<JointLimitTable> const t = parse(readBaked(suit));
        ASSERT_TRUE(t.has_value());
        for (double const a : {90.0, 120.0, 150.0}) {
            EXPECT_TRUE(limbWithinAnatomy(LimbKind::k_arm, sagittal(LimbKind::k_arm, a, 90.0),
                                          t->arm.roll_rest))
                << suit::name(suit) << " arm alpha_u " << a;
        }
        for (double const a : {30.0, 60.0, 90.0}) {
            for (double const knee : {30.0, 60.0, 90.0}) {
                EXPECT_TRUE(limbWithinAnatomy(LimbKind::k_leg, sagittal(LimbKind::k_leg, a, knee),
                                              t->leg.roll_rest))
                    << suit::name(suit) << " leg alpha_u " << a << " knee " << knee;
            }
        }
    }
}

TEST(LimbWithinAnatomyTest, DomainBendAndRollClasses) {
    for (LimbKind const kind : {LimbKind::k_arm, LimbKind::k_leg}) {
        LimbDomain const& dom = limbDomain(kind);
        LimbDirections const in = sagittal(kind, 30.0, 45.0);
        double const rest = *limbBend(kind, in).psi;
        EXPECT_TRUE(limbWithinAnatomy(kind, in, rest));
        LimbDirections d = in;
        for (double const t : {dom.theta_u.min - 0.01, dom.theta_u.max + 0.01}) {
            if (t < 0.0 || t > 180.0) continue;
            d = in;
            d.theta_u = t;
            EXPECT_FALSE(limbWithinAnatomy(kind, d, rest)) << "theta_u " << t;
        }
        for (double const a : {dom.alpha_u.min - 0.01, dom.alpha_u.max + 0.01}) {
            d = in;
            d.alpha_u = a > 180.0 ? a - 360.0 : a;
            EXPECT_FALSE(limbWithinAnatomy(kind, d, rest)) << "alpha_u " << a;
        }
        LimbDirections const folded = sagittal(kind, 30.0, dom.bend.max + 1.0);
        EXPECT_FALSE(limbWithinAnatomy(kind, folded, *limbBend(kind, folded).psi));
        double const half = dom.roll_half_window.max;
        EXPECT_TRUE(limbWithinAnatomy(kind, in, rest + half - 0.01));
        EXPECT_FALSE(limbWithinAnatomy(kind, in, rest + half + 0.01));
        LimbDirections const slight = sagittal(kind, 30.0, rollRuleMinBend(kind) - 1.0);
        EXPECT_TRUE(limbWithinAnatomy(kind, slight, *limbBend(kind, slight).psi + 170.0));
    }
}

TEST(LimbWithinAnatomyTest, TheRollWindowIsCyclic) {
    // A backward elbow bend in the sagittal plane has its hinge on -right: psi is 180.
    LimbDirections const back = sagittal(LimbKind::k_arm, 30.0, -45.0);
    ASSERT_NEAR(*limbBend(LimbKind::k_arm, back).psi, 180.0, 1e-9);
    EXPECT_TRUE(limbWithinAnatomy(LimbKind::k_arm, back, -170.0));
    EXPECT_TRUE(limbWithinAnatomy(LimbKind::k_arm, back, 179.0));
    EXPECT_FALSE(limbWithinAnatomy(LimbKind::k_arm, back, 0.0));
}

TEST(WithinAnatomyTest, RestIsAllOkAndTheTrunkVerdictIsWithinJointLimitsOwn) {
    for (suit::SuitType const suit : k_suits) {
        std::optional<JointLimitTable> const t = parse(readBaked(suit));
        ASSERT_TRUE(t.has_value());
        for (double const torso : {0.0, 20.0}) {
            SkeletonPose const pose = trunkPose(suit, torso, 0.0);
            JointLimitCheck const a = withinAnatomy(*t, pose);
            EXPECT_EQ(a.trunk_ok, withinJointLimits(*t, pose).trunk_ok);
            if (torso == 0.0) EXPECT_TRUE(a.all_ok) << suit::name(suit);
        }
    }
}

// The baked trees' `roll_rest` (the rest limb's roll) lies within 10 degrees of 0 or 180
// (measured: the arm's about -8.7, the leg's 180).
TEST(JointLimitTableFileTest, EachBakedRollRestIsNearZeroOrAHalfTurn) {
    for (suit::SuitType const suit : k_suits) {
        std::optional<JointLimitTable> const t = parse(readBaked(suit));
        ASSERT_TRUE(t.has_value());
        for (LimbKind const kind : {LimbKind::k_arm, LimbKind::k_leg}) {
            double const r = limbTree(*t, kind).roll_rest;
            double const off = std::min(std::abs(r), 180.0 - std::abs(r));
            EXPECT_LE(off, 10.0) << suit::name(suit) << " kind " << static_cast<int>(kind);
        }
    }
}

TEST(LimbWithinAnatomyTest, TheRollWindowHoldsOnBothSidesOfTheRest) {
    for (LimbKind const kind : {LimbKind::k_arm, LimbKind::k_leg}) {
        LimbDomain const& dom = limbDomain(kind);
        LimbDirections const in = sagittal(kind, 30.0, 45.0);
        double const psi = *limbBend(kind, in).psi;
        // psi - roll_rest is -lo when roll_rest = psi + lo, and +hi when roll_rest = psi - hi.
        double const lo = dom.roll_half_window.min;
        double const hi = dom.roll_half_window.max;
        auto const wrap = [](double a) { return a - (360.0 * std::ceil((a - 180.0) / 360.0)); };
        EXPECT_TRUE(limbWithinAnatomy(kind, in, wrap(psi + (lo - 0.01))));
        EXPECT_FALSE(limbWithinAnatomy(kind, in, wrap(psi + (lo + 0.01))));
        EXPECT_TRUE(limbWithinAnatomy(kind, in, wrap(psi - (hi - 0.01))));
        EXPECT_FALSE(limbWithinAnatomy(kind, in, wrap(psi - (hi + 0.01))));
    }
}

// The directions, in the same limb coordinates, of `u` bent by `bend` degrees toward the side
// whose `limbBend` roll is nearest `target_psi`; scans the circle of such `v` in 0.25 degree steps.
LimbDirections bentToward(LimbKind kind, LimbDirections const& rest, double bend,
                          double target_psi) {
    Vec3<double> const x{1.0, 0.0, 0.0};
    Vec3<double> const y{0.0, 1.0, 0.0};
    Vec3<double> const z{0.0, 0.0, 1.0};
    Vec3<double> const u = lateralDirection(rest.theta_u, rest.alpha_u, x, y, z);
    Vec3<double> const e1 = normalized(cross(u, std::fabs(u.x) < 0.9 ? x : y));
    Vec3<double> const e2 = cross(u, e1);
    LimbDirections best = rest;
    double best_gap = 1e9;
    for (int i = 0; i < 1440; ++i) {
        double const t = i * 0.25 * k_deg;
        Vec3<double> const v = u * std::cos(bend * k_deg) +
                               (e1 * std::cos(t) + e2 * std::sin(t)) * std::sin(bend * k_deg);
        std::array<double, 2> const c = lateralCoordinates(normalized(v));
        LimbDirections const d{rest.theta_u, rest.alpha_u, c[0], c[1]};
        LimbBend const b = limbBend(kind, d);
        if (!b.psi) continue;
        double const gap = cyclicGap(*b.psi, target_psi);
        if (gap < best_gap) {
            best_gap = gap;
            best = d;
        }
    }
    EXPECT_LT(best_gap, 1.0);
    return best;
}

TEST(WithinAnatomyTest, AnElbowBentBackwardFailsOnlyAtThatArm) {
    for (suit::SuitType const suit : k_suits) {
        std::optional<JointLimitTable> const t = parse(readBaked(suit));
        ASSERT_TRUE(t.has_value());
        SkeletonPose const rest = trunkPose(suit, 0.0, 0.0);
        for (Limb const arm : {Limb::k_left_arm, Limb::k_right_arm}) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " limb " << toUnderlying(arm));
            LimbDirections const r = directionsOf(suit, rest, arm);
            // Same upper arm, a 60 degree elbow with the roll opposite the rest roll; and, as the
            // control, the same elbow with the rest roll.
            LimbDirections const back =
                bentToward(LimbKind::k_arm, r, 60.0, t->arm.roll_rest + 180.0);
            LimbDirections const front = bentToward(LimbKind::k_arm, r, 60.0, t->arm.roll_rest);
            JointLimitCheck const bad = withinAnatomy(*t, withLimb(suit, rest, arm, back));
            EXPECT_TRUE(bad.trunk_ok);
            EXPECT_FALSE(bad.all_ok);
            for (Limb const limb : k_limbs) {
                EXPECT_EQ(bad.limb_ok[toUnderlying(limb)], limb != arm)
                    << "limb " << toUnderlying(limb);
            }
            EXPECT_TRUE(withinAnatomy(*t, withLimb(suit, rest, arm, front)).all_ok);
        }
    }
}

// The pose's limb verdicts: withinJointLimits' limb_ok implies withinAnatomy's, for random
// poses whose limbs lie in random allowed leaves of the baked trees (trunk inside its ranges).
TEST(WithinAnatomyTest, AnAllowedLimbIsAnatomicalOverRandomPosesInAllowedLeaves) {
    std::mt19937 rng(20261006);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    auto const uniform = [&](double lo, double hi) { return lo + (hi - lo) * unit(rng); };
    int allowed = 0;
    int poses = 0;
    for (suit::SuitType const suit : k_suits) {
        std::optional<JointLimitTable> const t = parse(readBaked(suit));
        ASSERT_TRUE(t.has_value());
        std::array<std::vector<LimitNodeBox>, 2> boxes;
        for (LimbKind const kind : {LimbKind::k_arm, LimbKind::k_leg}) {
            for (LimitLeaf const& leaf : limitLeaves(limbTree(*t, kind))) {
                if (leaf.state == k_a) boxes[toUnderlying(kind)].push_back(leaf.box);
            }
            ASSERT_FALSE(boxes[toUnderlying(kind)].empty()) << suit::name(suit);
        }
        for (int n = 0; n < 667; ++n, ++poses) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pose " << n);
            SkeletonPose pose = trunkPose(suit, uniform(t->torso_pitch.min, t->torso_pitch.max),
                                          uniform(t->head_pitch.min, t->head_pitch.max));
            for (Limb const limb : k_limbs) {
                std::vector<LimitNodeBox> const& bs = boxes[toUnderlying(limbKind(limb))];
                LimitNodeBox const& b = bs[rng() % bs.size()];
                auto const in = [&](std::size_t k) {
                    return uniform(b.range[k].min, b.range[k].max);
                };
                pose = withLimb(suit, pose, limb, dirs(in(0), in(1), in(2), in(3)));
            }
            JointLimitCheck const limits = withinJointLimits(*t, pose);
            JointLimitCheck const anatomy = withinAnatomy(*t, pose);
            for (Limb const limb : k_limbs) {
                std::size_t const i = toUnderlying(limb);
                if (!limits.limb_ok[i]) continue;
                ++allowed;
                EXPECT_TRUE(anatomy.limb_ok[i]) << "limb " << i;
            }
        }
    }
    EXPECT_GE(poses, 2000);
    // Most sampled limbs survive the joint round trip into their leaf.
    EXPECT_GT(allowed, poses * 2);
}

// A right limb and its mirror image as a left limb (segment vectors reflected through the
// parent's sagittal plane) have the same roll through jointAngles and limbBend.
TEST(WithinAnatomyTest, MirrorImageLimbsHaveTheSameRollThroughJointAngles) {
    std::mt19937 rng(7);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    auto const uniform = [&](double lo, double hi) { return lo + (hi - lo) * unit(rng); };
    suit::SuitType const suit = suit::SuitType::k_medium;
    int compared = 0;
    for (int n = 0; n < 50; ++n) {
        SkeletonPose pose = trunkPose(suit, uniform(-10.0, 10.0), uniform(-30.0, 30.0));
        for (auto const& [right, left] : {std::array{Limb::k_right_arm, Limb::k_left_arm},
                                          std::array{Limb::k_right_leg, Limb::k_left_leg}}) {
            pose = withLimb(suit, pose, right,
                            dirs(uniform(10.0, 170.0), uniform(-180.0, 180.0), uniform(10.0, 170.0),
                                 uniform(-180.0, 180.0)));
            LimbBones const rb = limbBones(right);
            LimbBones const lb = limbBones(left);
            Vec3<double> const side = pose.bones[toUnderlying(rb.parent)].right;
            auto const mirror = [&](Vec3<Length> const& v) {
                Vec3<double> const m{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm),
                                     v.z.numerical_value_in(mm)};
                Vec3<double> const r = m - side * (2.0 * dot(m, side));
                return Vec3<Length>{r.x * mm, r.y * mm, r.z * mm};
            };
            auto const o = [&](Bone b) { return pose.bones[toUnderlying(b)].origin; };
            Vec3<Length> const upper = mirror(o(rb.second) - o(rb.first));
            Vec3<Length> const lower = mirror(o(rb.end) - o(rb.second));
            pose.bones[toUnderlying(lb.second)].origin = o(lb.first) + upper;
            pose.bones[toUnderlying(lb.end)].origin = o(lb.second) + lower;
            JointAngles const a = jointAngles(suit, pose);
            LimbKind const kind = limbKind(right);
            LimbBend const br = limbBend(kind, a.limbs[toUnderlying(right)]);
            LimbBend const bl = limbBend(kind, a.limbs[toUnderlying(left)]);
            EXPECT_NEAR(br.phi, bl.phi, 1e-6);
            ASSERT_EQ(br.psi.has_value(), bl.psi.has_value());
            if (br.psi) {
                ++compared;
                EXPECT_NEAR(cyclicGap(*br.psi, *bl.psi), 0.0, 1e-6) << "pose " << n;
            }
        }
    }
    EXPECT_GT(compared, 50);
}

// --- the neck rule: withinJointLimits, withinAnatomy and clampToJointLimits ---

JointLimitTable bakedTable(suit::SuitType suit) {
    std::optional<JointLimitTable> const t = parse(readBaked(suit));
    EXPECT_TRUE(t.has_value()) << suit::name(suit);
    return t.value_or(openTable(suit));
}

// A trunk pose (degrees) whose neck is `lookNeckPitch` of the head pitch plus `neck_offset`
// (radians).
SkeletonPose neckPose(suit::SuitType suit, double torso_deg, double head_deg, double neck_offset) {
    double const head = head_deg * k_deg;
    return torsoSkeletonPose(stateOf(suit), aimDirFromYawPitch(0.6, 0.0),
                             BodyMotion{.torso_pitch = torso_deg * k_deg,
                                        .head_pitch = head,
                                        .neck_pitch = lookNeckPitch(head) + neck_offset});
}

// `pose` with every limb moved to the centre of an allowed leaf of its tree in `t` (the first, in
// leaf order, whose centre survives the joint round trip for both sides).
SkeletonPose withAllowedLimbs(suit::SuitType suit, JointLimitTable const& t, SkeletonPose pose) {
    for (auto const& [left, right] : {std::array{Limb::k_left_arm, Limb::k_right_arm},
                                      std::array{Limb::k_left_leg, Limb::k_right_leg}}) {
        bool found = false;
        for (LimitLeaf const& leaf : limitLeaves(limbTree(t, limbKind(left)))) {
            if (leaf.state != k_a) continue;
            auto const c = [&](std::size_t k) {
                return 0.5 * (leaf.box.range[k].min + leaf.box.range[k].max);
            };
            LimbDirections const d = dirs(c(0), c(1), c(2), c(3));
            SkeletonPose const p = withLimb(suit, withLimb(suit, pose, left, d), right, d);
            JointLimitCheck const check = withinJointLimits(t, p);
            if (check.limb_ok[toUnderlying(left)] && check.limb_ok[toUnderlying(right)]) {
                pose = p;
                found = true;
                break;
            }
        }
        EXPECT_TRUE(found) << suit::name(suit) << " limb " << toUnderlying(left);
    }
    return pose;
}

double midOf(AngleRange r) { return 0.5 * (r.min + r.max); }

TEST(NeckRuleTest, ANeckOffTheRuleFailsTheTrunkAndKeepsTheLimbVerdicts) {
    for (suit::SuitType const suit : k_suits) {
        JointLimitTable const t = bakedTable(suit);
        double const torso = midOf(k_torso_pitch_range);
        for (double const head : {-20.0, 0.0, 20.0}) {
            SkeletonPose const on = withAllowedLimbs(suit, t, neckPose(suit, torso, head, 0.0));
            JointLimitCheck const limits_on = withinJointLimits(t, on);
            JointLimitCheck const anatomy_on = withinAnatomy(t, on);
            ASSERT_TRUE(limits_on.trunk_ok) << suit::name(suit) << " head " << head;
            for (double const off : {1e-3, -1e-3}) {
                SCOPED_TRACE(::testing::Message()
                             << suit::name(suit) << " head " << head << " off " << off);
                SkeletonPose const pose =
                    withAllowedLimbs(suit, t, neckPose(suit, torso, head, off));
                JointLimitCheck const limits = withinJointLimits(t, pose);
                JointLimitCheck const anatomy = withinAnatomy(t, pose);
                EXPECT_FALSE(limits.trunk_ok);
                EXPECT_FALSE(limits.all_ok);
                EXPECT_EQ(limits.limb_ok, limits_on.limb_ok);
                EXPECT_FALSE(anatomy.trunk_ok);
                EXPECT_FALSE(anatomy.all_ok);
                EXPECT_EQ(anatomy.limb_ok, anatomy_on.limb_ok);
            }
        }
    }
}

TEST(NeckRuleTest, AnAllowedPoseWithTheNeckOnTheRuleIsReturnedBitForBitOnTheBakedTable) {
    for (suit::SuitType const suit : k_suits) {
        JointLimitTable const t = bakedTable(suit);
        for (double const head : {-30.0, 0.0, 25.0}) {
            SkeletonPose const pose =
                withAllowedLimbs(suit, t, neckPose(suit, midOf(k_torso_pitch_range), head, 0.0));
            ASSERT_TRUE(withinJointLimits(t, pose).all_ok) << suit::name(suit) << " " << head;
            EXPECT_TRUE(samePose(clampToJointLimits(t, pose), pose))
                << suit::name(suit) << " head " << head;
        }
    }
}

TEST(NeckRuleTest, ANeckOffTheRuleIsRebuiltOnTheRuleKeepingPelvisLegsAndArmDirections) {
    for (suit::SuitType const suit : k_suits) {
        JointLimitTable const t = bakedTable(suit);
        double const torso = midOf(k_torso_pitch_range) + 3.0;
        for (double const head : {-30.0, 0.0, 25.0}) {
            for (double const off : {1e-3, -1e-3}) {
                SCOPED_TRACE(::testing::Message()
                             << suit::name(suit) << " head " << head << " off " << off);
                SkeletonPose const pose =
                    withAllowedLimbs(suit, t, neckPose(suit, torso, head, off));
                JointAngles const before = jointAngles(suit, pose);
                ASSERT_FALSE(before.trunk_consistent);
                SkeletonPose const out = clampToJointLimits(t, pose);
                JointAngles const after = jointAngles(suit, out);
                EXPECT_TRUE(after.trunk_consistent);
                EXPECT_LE(std::fabs(after.trunk.torso_pitch / k_deg - torso),
                          k_clamp_inset_deg + 1e-9);
                EXPECT_LE(std::fabs(after.trunk.head_pitch / k_deg - head),
                          k_clamp_inset_deg + 1e-9);
                for (Bone const b :
                     {Bone::k_pelvis, Bone::k_left_thigh, Bone::k_left_shin, Bone::k_left_foot,
                      Bone::k_right_thigh, Bone::k_right_shin, Bone::k_right_foot}) {
                    EXPECT_TRUE(sameBone(out.bones[toUnderlying(b)], pose.bones[toUnderlying(b)]))
                        << "bone " << toUnderlying(b);
                }
                for (Limb const arm : {Limb::k_left_arm, Limb::k_right_arm}) {
                    LimbDirections const& b = before.limbs[toUnderlying(arm)];
                    LimbDirections const& a = after.limbs[toUnderlying(arm)];
                    EXPECT_NEAR(a.theta_u, b.theta_u, 1e-9);
                    EXPECT_LE(cyclicGap(a.alpha_u, b.alpha_u), 1e-9);
                    EXPECT_NEAR(a.theta_v, b.theta_v, 1e-9);
                    EXPECT_LE(cyclicGap(a.alpha_v, b.alpha_v), 1e-9);
                }
                EXPECT_TRUE(samePose(clampToJointLimits(t, out), out));
            }
        }
    }
}

TEST(NeckRuleTest, AHeadPitchOutOfRangeIsClampedWithTheNeckOnTheRule) {
    for (suit::SuitType const suit : k_suits) {
        JointLimitTable const t = bakedTable(suit);
        for (double const head : {k_head_pitch_range.min - 15.0, k_head_pitch_range.max + 15.0}) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " head " << head);
            SkeletonPose const out =
                clampToJointLimits(t, neckPose(suit, midOf(k_torso_pitch_range), head, 0.0));
            EXPECT_TRUE(jointAngles(suit, out).trunk_consistent);
            EXPECT_TRUE(withinJointLimits(t, out).all_ok);
        }
    }
}

}  // namespace
}  // namespace unbound
