/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Test contract, the generator library: nodeMovementBoundMm (formula classes and
// falsification), the envelope field (falsification against the posed moving trunk parts),
// limbEndRadiusMm, limbLengthSlackMm, the trunk part lists, and buildLimbLimitTree at reduced depth
// (A1 determinism, well-formedness, the documented root grid, deeper never admits less).
#include "src/unbound/animation/joint_limit_build.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <random>
#include <span>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/joint_angles.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_deg = std::numbers::pi / 180.0;
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<LimbKind, 2> k_kinds = {LimbKind::k_arm, LimbKind::k_leg};

Vec3<double> const k_x{1.0, 0.0, 0.0};
Vec3<double> const k_y{0.0, 1.0, 0.0};
Vec3<double> const k_z{0.0, 0.0, 1.0};

double mmOf(Length l) { return l.numerical_value_in(mm); }
double mmOf(MilliMeterI32 l) { return static_cast<double>(l.numerical_value_in(mm)); }

LimitNodeBox boxOf(AngleRange tu, AngleRange au, AngleRange tv, AngleRange av) {
    return LimitNodeBox{{tu, au, tv, av}};
}

double halfRad(AngleRange r) { return 0.5 * (r.max - r.min) * k_deg; }

// --- nodeMovementBoundMm, formula classes ---

TEST(NodeMovementBoundTest, AZeroWidthBoxGivesZero) {
    LimitNodeBox const b = boxOf({40.0, 40.0}, {10.0, 10.0}, {120.0, 120.0}, {-30.0, -30.0});
    EXPECT_EQ(nodeMovementBoundMm(b, LimbSolidLevel::k_upper, 300.0, 280.0), 0.0);
    EXPECT_EQ(nodeMovementBoundMm(b, LimbSolidLevel::k_lower, 300.0, 280.0), 0.0);
}

TEST(NodeMovementBoundTest, ABoxContainingTheEquatorUsesSineOne) {
    LimitNodeBox const b = boxOf({80.0, 100.0}, {0.0, 20.0}, {50.0, 50.0}, {0.0, 0.0});
    double const s_u = halfRad(b.range[0]) + halfRad(b.range[1]) * 1.0;
    EXPECT_NEAR(nodeMovementBoundMm(b, LimbSolidLevel::k_upper, 250.0, 0.0), 250.0 * s_u, 1e-9);
}

TEST(NodeMovementBoundTest, ABoxNearAPoleUsesItsLargerSine) {
    for (AngleRange const theta : {AngleRange{10.0, 20.0}, AngleRange{160.0, 170.0}}) {
        LimitNodeBox const b = boxOf(theta, {0.0, 40.0}, {90.0, 90.0}, {5.0, 5.0});
        double const s = std::max(std::sin(theta.min * k_deg), std::sin(theta.max * k_deg));
        double const s_u = halfRad(b.range[0]) + halfRad(b.range[1]) * s;
        EXPECT_NEAR(nodeMovementBoundMm(b, LimbSolidLevel::k_upper, 100.0, 0.0), 100.0 * s_u, 1e-9);
    }
}

TEST(NodeMovementBoundTest, TheLowerLevelAddsTheElbowMovementAndTheUpperIgnoresTheUpperLength) {
    LimitNodeBox const b = boxOf({30.0, 40.0}, {0.0, 10.0}, {100.0, 120.0}, {-20.0, 0.0});
    double const s_u = halfRad(b.range[0]) + halfRad(b.range[1]) * std::sin(40.0 * k_deg);
    double const s_v = halfRad(b.range[2]) + halfRad(b.range[3]) * std::sin(100.0 * k_deg);
    EXPECT_EQ(nodeMovementBoundMm(b, LimbSolidLevel::k_upper, 200.0, 0.0),
              nodeMovementBoundMm(b, LimbSolidLevel::k_upper, 200.0, 999.0));
    EXPECT_NEAR(nodeMovementBoundMm(b, LimbSolidLevel::k_lower, 200.0, 300.0),
                300.0 * s_u + 200.0 * s_v, 1e-9);
}

// --- nodeMovementBoundMm, falsification ---

// A random node of `kind`'s root grid at `depth`: a random root, then random children.
LimitNodeBox randomNode(LimbKind kind, int depth, std::mt19937& rng) {
    LimbRootGrid const& g = limbRootGrid(kind);
    LimbDomain const& d = limbDomain(kind);
    std::array<double, 4> const origin = {d.theta_u.min, d.alpha_u.min, k_theta_v_domain.min,
                                          k_alpha_v_domain.min};
    LimitNodeBox box{};
    for (std::size_t k = 0; k < 4; ++k) {
        std::uniform_int_distribution<int> cell(0, g.counts[k] - 1);
        double const lo = origin[k] + cell(rng) * g.cell_deg[k];
        box.range[k] = AngleRange{lo, lo + g.cell_deg[k]};
    }
    std::uniform_int_distribution<std::uint32_t> child(0, k_limit_child_count - 1);
    for (int i = 0; i < depth; ++i) box = limitChildBox(box, child(rng));
    return box;
}

double centre(AngleRange r) { return 0.5 * (r.min + r.max); }

TEST(NodeMovementBoundTest, NoAxisPointOfARandomNodeMovesFartherThanTheBound) {
    std::mt19937 rng(7);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    for (LimbKind const kind : k_kinds) {
        double const upper =
            limbRestLengthsMm(suit::SuitType::k_heavy,
                              kind == LimbKind::k_arm ? Limb::k_right_arm : Limb::k_right_leg)[0];
        for (int depth = 0; depth <= k_max_depth; ++depth) {
            double worst_ratio = 0.0;
            for (int n = 0; n < 10'000; ++n) {
                LimitNodeBox const b = randomNode(kind, depth, rng);
                double const reach = 600.0 * unit(rng);
                Vec3<double> const uc =
                    lateralDirection(centre(b.range[0]), centre(b.range[1]), k_x, k_y, k_z);
                Vec3<double> const vc =
                    lateralDirection(centre(b.range[2]), centre(b.range[3]), k_x, k_y, k_z);
                double const bound_u =
                    nodeMovementBoundMm(b, LimbSolidLevel::k_upper, reach, upper);
                double const bound_v =
                    nodeMovementBoundMm(b, LimbSolidLevel::k_lower, reach, upper);
                for (int p = 0; p < 100; ++p) {
                    auto const in = [&](std::size_t k) {
                        return b.range[k].min + (b.range[k].max - b.range[k].min) * unit(rng);
                    };
                    Vec3<double> const u = lateralDirection(in(0), in(1), k_x, k_y, k_z);
                    Vec3<double> const v = lateralDirection(in(2), in(3), k_x, k_y, k_z);
                    double const moved_u = magnitude((u - uc) * reach);
                    double const moved_v = magnitude((u - uc) * upper + (v - vc) * reach);
                    ASSERT_LE(moved_u, bound_u + 1e-9);
                    ASSERT_LE(moved_v, bound_v + 1e-9);
                    if (bound_v > 0.0) worst_ratio = std::max(worst_ratio, moved_v / bound_v);
                }
            }
            std::printf("[measured] movement bound kind %d depth %d: worst moved/bound %.3f\n",
                        static_cast<int>(kind), depth, worst_ratio);
        }
    }
}

// --- buildLimbLimitTree's roll bound, falsification ---

double cyclicDistance(double a, double b) {
    double const d = std::fmod(std::fabs(a - b), 360.0);
    return std::min(d, 360.0 - d);
}

// `e_psi` of buildLimbLimitTree's Doxygen for `b` (degrees), or nullopt where it is unbounded.
std::optional<double> rollBoundDeg(LimbKind kind, LimitNodeBox const& b, LimbBend const& c) {
    double const s_u = nodeMovementBoundMm(b, LimbSolidLevel::k_upper, 1.0, 0.0);
    double const s_v = nodeMovementBoundMm(b, LimbSolidLevel::k_lower, 1.0, 0.0);
    double const e = s_u + s_v;
    double const phi_low = std::max(0.0, c.phi - (e / k_deg));
    double const phi_high = std::min(180.0, c.phi + (e / k_deg));
    double const rule_low = std::max(phi_low, rollRuleMinBend(kind));
    double const sin_min = std::min(std::sin(rule_low * k_deg), std::sin(phi_high * k_deg));
    SphericalDirection const r = rollReference(kind);
    Vec3<double> const u0 = lateralDirection(r.theta, r.alpha, k_x, k_y, k_z);
    Vec3<double> const uc = lateralDirection(centre(b.range[0]), centre(b.range[1]), k_x, k_y, k_z);
    double const beta_max =
        std::min(std::numbers::pi, std::acos(std::clamp(dot(u0, uc), -1.0, 1.0)) + s_u);
    if (!c.psi || e >= sin_min || beta_max >= k_roll_bound_cutoff_deg * k_deg) return std::nullopt;
    return (std::asin(e / sin_min) + (s_u / std::cos(0.5 * beta_max))) / k_deg;
}

// ISSUE 26-10-01-14 Limb roll snap and roll-bound tests
TEST(RollBoundTest, NoSampleOfARandomNodeRollsFartherFromTheCentreThanTheBound) {
    std::mt19937 rng(11);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    for (LimbKind const kind : k_kinds) {
        for (int depth = 0; depth <= k_max_depth; ++depth) {
            double worst_ratio = 0.0;
            int tested = 0;
            while (tested < 10'000) {
                LimitNodeBox const b = randomNode(kind, depth, rng);
                LimbDirections const cd{centre(b.range[0]), centre(b.range[1]), centre(b.range[2]),
                                        centre(b.range[3])};
                LimbBend const c = limbBend(kind, cd);
                std::optional<double> const bound = rollBoundDeg(kind, b, c);
                if (!bound) continue;
                ++tested;
                if (c.phi < rollRuleMinBend(kind)) continue;
                for (int p = 0; p < 100; ++p) {
                    auto const in = [&](std::size_t k) {
                        return b.range[k].min + (b.range[k].max - b.range[k].min) * unit(rng);
                    };
                    LimbBend const s = limbBend(kind, LimbDirections{in(0), in(1), in(2), in(3)});
                    if (s.phi < rollRuleMinBend(kind) || !s.psi) continue;
                    double const gap = cyclicDistance(*s.psi, *c.psi);
                    ASSERT_LE(gap, *bound + 1e-9)
                        << "kind " << static_cast<int>(kind) << " depth " << depth << " box ["
                        << b.range[0].min << "," << b.range[0].max << "]x[" << b.range[1].min << ","
                        << b.range[1].max << "]x[" << b.range[2].min << "," << b.range[2].max
                        << "]x[" << b.range[3].min << "," << b.range[3].max << "]";
                    worst_ratio = std::max(worst_ratio, gap / *bound);
                }
            }
            std::printf("[measured] roll bound kind %d depth %d: worst gap/bound %.3f\n",
                        static_cast<int>(kind), depth, worst_ratio);
        }
    }
}

// --- trunk parts, end radius, length slack ---

bool contains(std::span<BodyPartKind const> parts, BodyPartKind k) {
    return std::find(parts.begin(), parts.end(), k) != parts.end();
}

TEST(TrunkPartsTest, TheListsFollowTheNeckShareAndTheDocumentedParts) {
    using K = BodyPartKind;
    auto const same = [](std::span<BodyPartKind const> got, std::vector<K> want) {
        EXPECT_EQ(got.size(), want.size());
        for (K const k : want) EXPECT_TRUE(contains(got, k)) << static_cast<int>(k);
    };
    bool const neck_moves = k_look_neck_share > 0.0;
    std::span<BodyPartKind const> const arm_static = staticTrunkParts(LimbKind::k_arm);
    std::span<BodyPartKind const> const arm_moving = movingTrunkParts(LimbKind::k_arm);
    EXPECT_EQ(contains(arm_moving, K::k_neck), neck_moves);
    EXPECT_EQ(contains(arm_static, K::k_neck), !neck_moves);
    std::vector<K> arm_static_want{K::k_yoke, K::k_chest};
    std::vector<K> arm_moving_want{K::k_head, K::k_jaw, K::k_abdomen, K::k_pelvis};
    (neck_moves ? arm_moving_want : arm_static_want).push_back(K::k_neck);
    same(arm_static, arm_static_want);
    same(arm_moving, arm_moving_want);
    same(staticTrunkParts(LimbKind::k_leg), {K::k_pelvis});
    same(movingTrunkParts(LimbKind::k_leg),
         {K::k_abdomen, K::k_chest, K::k_yoke, K::k_neck, K::k_head, K::k_jaw});
    for (LimbKind const kind : k_kinds) {
        for (K const k : staticTrunkParts(kind)) {
            EXPECT_FALSE(contains(movingTrunkParts(kind), k))
                << static_cast<int>(kind) << " " << static_cast<int>(k);
        }
        EXPECT_FALSE(contains(staticTrunkParts(kind), K::k_backpack));
        EXPECT_FALSE(contains(movingTrunkParts(kind), K::k_backpack));
    }
}

TEST(TrunkPartsTest, NoLimbPartIsAdjacentToAMovingTrunkPart) {
    using K = BodyPartKind;
    for (LimbKind const kind : k_kinds) {
        std::vector<K> const limb =
            kind == LimbKind::k_arm
                ? std::vector<K>{K::k_shoulder_joint, K::k_upper_arm, K::k_elbow_joint,
                                 K::k_forearm, K::k_hand}
                : std::vector<K>{K::k_hip_joint, K::k_thigh,       K::k_knee_joint,
                                 K::k_shin,      K::k_ankle_joint, K::k_foot};
        for (K const trunk : movingTrunkParts(kind)) {
            for (K const l : limb) {
                for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
                    EXPECT_FALSE(partsAdjacent(l, side, trunk, BodySide::k_center))
                        << static_cast<int>(kind) << " " << static_cast<int>(l) << " "
                        << static_cast<int>(trunk);
                }
            }
        }
    }
}

BodyPart const& rightCorePart(suit::SuitType suit, BodyPartKind kind) {
    for (BodyPart const& p : suitCoreBody(suit)) {
        if (p.kind == kind && p.side == BodySide::k_right) return p;
    }
    ADD_FAILURE() << "no part " << static_cast<int>(kind);
    return suitCoreBody(suit)[0];
}

double distMm(FrameOffsetMm a, FrameOffsetMm b) {
    return std::hypot(mmOf(a.right - b.right), mmOf(a.forward - b.forward), mmOf(a.up - b.up));
}

TEST(LimbEndRadiusTest, HoldsTheCoreHandAndIsItsReachRoundedUp) {
    for (suit::SuitType const suit : k_suits) {
        BodyPart const& hand = rightCorePart(suit, BodyPartKind::k_hand);
        FrameOffsetMm const wrist = suitSkeleton(suit).joint[toUnderlying(Bone::k_right_hand)];
        double const reach = distMm(hand.a, wrist) + std::max({mmOf(hand.half_extents.right),
                                                               mmOf(hand.half_extents.forward),
                                                               mmOf(hand.half_extents.up)});
        double const r = limbEndRadiusMm(suit, LimbKind::k_arm);
        EXPECT_GE(r, reach) << suit::name(suit);
        EXPECT_LT(r, reach + 1.0) << suit::name(suit);
        EXPECT_EQ(r, std::ceil(r));
    }
}

TEST(LimbEndRadiusTest, HoldsTheCoreFootBoxCornersAndTheAnkleBall) {
    for (suit::SuitType const suit : k_suits) {
        BodyPart const& foot = rightCorePart(suit, BodyPartKind::k_foot);
        BodyPart const& ankle_ball = rightCorePart(suit, BodyPartKind::k_ankle_joint);
        FrameOffsetMm const ankle = suitSkeleton(suit).joint[toUnderlying(Bone::k_right_foot)];
        double const half_right =
            std::max(mmOf(foot.half_extents.right), mmOf(foot.taper_bottom_half_right));
        double worst = distMm(ankle_ball.a, ankle) + mmOf(ankle_ball.radius);
        for (double const sr : {-1.0, 1.0}) {
            for (double const sf : {-1.0, 1.0}) {
                for (double const su : {-1.0, 1.0}) {
                    double const dr = mmOf(foot.a.right - ankle.right) + sr * half_right;
                    double const df =
                        mmOf(foot.a.forward - ankle.forward) + sf * mmOf(foot.half_extents.forward);
                    double const du = mmOf(foot.a.up - ankle.up) + su * mmOf(foot.half_extents.up);
                    worst = std::max(worst, std::hypot(dr, df, du));
                }
            }
        }
        double const r = limbEndRadiusMm(suit, LimbKind::k_leg);
        EXPECT_GE(r, worst) << suit::name(suit);
        EXPECT_LT(r, worst + 1.0) << suit::name(suit);
    }
}

TEST(LimbLengthSlackTest, TheArmSlackIsTheProportionsDifferenceAndTheLegHasNone) {
    for (suit::SuitType const suit : k_suits) {
        BodyProportions const& p = suitGeometry(suit).body_proportions;
        std::array<double, 2> const rest = limbRestLengthsMm(suit, Limb::k_right_arm);
        std::array<double, 2> const slack = limbLengthSlackMm(suit, LimbKind::k_arm);
        EXPECT_NEAR(slack[0], std::abs(rest[0] - mmOf(p.upper_arm_length)), 1e-9);
        EXPECT_NEAR(slack[1], std::abs(rest[1] - mmOf(p.forearm_length)), 1e-9);
        EXPECT_EQ(limbLengthSlackMm(suit, LimbKind::k_leg), (std::array<double, 2>{0.0, 0.0}));
    }
}

// --- envelope field, falsification (the trunk posed by the neck rule) ---

PlayerState stateOf(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{-300 * mm, 250 * mm, 40 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.grounded = true;
    return state;
}

// The Euclidean distance (mm) from `p` to posed core part `part`, 0 inside: bodyPartOutsideMm for
// every shape whose value is the exact distance; for an ellipsoid (whose bodyPartOutsideMm is only
// a lower bound) the exact distance by bisection on the closest-point equation.
double euclideanOutsideMm(PlayerState const& state, BodyPartPose const& part,
                          Vec3<Length> const& p) {
    double const outside = posedBodyPartOutsideMm(state, BodyLayer::k_core, part, p);
    if (part.shape != BodyPartShape::k_ellipsoid || outside <= 0.0) return std::max(outside, 0.0);
    Vec3<Length> const rel = p - part.box.center;
    std::array<double, 3> const y = {std::abs(mmOf(dot(rel, part.box.right))),
                                     std::abs(mmOf(dot(rel, part.box.up))),
                                     std::abs(mmOf(dot(rel, part.box.forward)))};
    std::array<double, 3> const e = {mmOf(part.box.half_extents.x), mmOf(part.box.half_extents.y),
                                     mmOf(part.box.half_extents.z)};
    auto const f = [&](double t) {
        double sum = 0.0;
        for (std::size_t i = 0; i < 3; ++i) {
            double const r = e[i] * y[i] / (t + e[i] * e[i]);
            sum += r * r;
        }
        return sum - 1.0;
    };
    double lo = 0.0;
    double hi = std::hypot(y[0], y[1], y[2]) * std::max({e[0], e[1], e[2]}) + 1.0;
    for (int i = 0; i < 200; ++i) {
        double const mid = 0.5 * (lo + hi);
        (f(mid) > 0.0 ? lo : hi) = mid;
    }
    double d2 = 0.0;
    for (std::size_t i = 0; i < 3; ++i) {
        double const x = e[i] * e[i] * y[i] / (lo + e[i] * e[i]);
        d2 += (x - y[i]) * (x - y[i]);
    }
    return std::sqrt(d2);
}

TEST(EnvelopeFieldTest, TheLowerBoundNeverExceedsTheDistanceToTheMovingTrunkParts) {
    std::mt19937 rng(99);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = stateOf(suit);
        for (LimbKind const kind : k_kinds) {
            SCOPED_TRACE(::testing::Message()
                         << suit::name(suit) << " kind " << static_cast<int>(kind));
            EnvelopeField const field =
                buildEnvelopeField(suit, kind, k_torso_pitch_range, k_head_pitch_range);
            ASSERT_EQ(field.values.size(),
                      static_cast<std::size_t>(field.count[0] * field.count[1] * field.count[2]));
            EXPECT_EQ(field.kind, kind);
            std::span<BodyPartKind const> const moving = movingTrunkParts(kind);
            Bone const parent_bone = kind == LimbKind::k_arm ? Bone::k_chest : Bone::k_pelvis;
            int positive = 0;
            int samples = 0;
            for (int pose_n = 0; pose_n < 100; ++pose_n) {
                double const torso =
                    k_torso_pitch_range.min +
                    (k_torso_pitch_range.max - k_torso_pitch_range.min) * unit(rng);
                double const head = k_head_pitch_range.min +
                                    (k_head_pitch_range.max - k_head_pitch_range.min) * unit(rng);
                SkeletonPose const pose =
                    torsoSkeletonPose(state, Vec3<double>{1.0, 0.0, 0.0},
                                      BodyMotion{.torso_pitch = torso * k_deg,
                                                 .head_pitch = head * k_deg,
                                                 .neck_pitch = lookNeckPitch(head * k_deg)});
                BoneFrame const& parent = pose.bones[toUnderlying(parent_bone)];
                BodyPartPoses const parts = bodyPartPosesOn(state, pose, BodyLayer::k_core);
                for (int n = 0; n < 1000; ++n) {
                    // The field box grown by 100 mm, so a few points fall outside the grid.
                    Vec3<double> p{};
                    for (std::size_t k = 0; k < 3; ++k) {
                        double const lo = field.origin_mm[k] - 100.0;
                        double const hi =
                            field.origin_mm[k] +
                            k_envelope_cell_mm * static_cast<double>(field.count[k] - 1) + 100.0;
                        (k == 0 ? p.x : k == 1 ? p.y : p.z) = lo + (hi - lo) * unit(rng);
                    }
                    Vec3<Length> const world = parent.origin + parent.right * (p.x * mm) +
                                               parent.forward * (p.y * mm) + parent.up * (p.z * mm);
                    double exact = 1e300;
                    for (std::size_t i = 0; i < parts.count; ++i) {
                        BodyPartPose const& part = parts.parts[i];
                        if (part.side != BodySide::k_center || !contains(moving, part.kind)) {
                            continue;
                        }
                        exact = std::min(exact, euclideanOutsideMm(state, part, world));
                    }
                    double const bound = envelopeLowerBoundMm(field, p);
                    ++samples;
                    if (bound > 0.0) ++positive;
                    ASSERT_LE(bound, exact + 1e-6) << "point " << p.x << " " << p.y << " " << p.z
                                                   << " torso " << torso << " head " << head;
                }
            }
            // The bound is informative somewhere, not only trivially non-positive.
            EXPECT_GT(positive, samples / 10);
        }
    }
}

// --- buildLimbLimitTree at reduced depth ---

TEST(BuildLimbLimitTreeTest, IsDeterministicWellFormedAndOnTheDocumentedRootGrid) {
    for (LimbKind const kind : k_kinds) {
        SCOPED_TRACE(static_cast<int>(kind));
        LimbLimitTree const a = buildLimbLimitTree(suit::SuitType::k_medium, kind, 0);
        LimbLimitTree const b = buildLimbLimitTree(suit::SuitType::k_medium, kind, 0);
        EXPECT_EQ(a, b);
        LimbRootGrid const& g = limbRootGrid(kind);
        EXPECT_EQ(a.root_counts, g.counts);
        EXPECT_EQ(a.root_cell_deg, g.cell_deg);
        EXPECT_EQ(a.theta_u, limbDomain(kind).theta_u);
        EXPECT_EQ(a.alpha_u, limbDomain(kind).alpha_u);
        EXPECT_EQ(a.max_depth, 0);
        std::size_t const roots =
            static_cast<std::size_t>(g.counts[0]) * g.counts[1] * g.counts[2] * g.counts[3];
        EXPECT_EQ(a.nodes.size(), roots);
        for (std::uint32_t const n : a.nodes) EXPECT_NE(limitNodeState(n), LimitNodeState::k_split);
    }
}

TEST(BuildLimbLimitTreeTest,
     ADeeperTreeIsWellFormedDeterministicAndAdmitsEveryPoseTheShallowOneDoes) {
    suit::SuitType const suit = suit::SuitType::k_light;
    LimbKind const kind = LimbKind::k_leg;
    LimbLimitTree const shallow = buildLimbLimitTree(suit, kind, 0);
    LimbLimitTree const deep = buildLimbLimitTree(suit, kind, 1);
    EXPECT_EQ(deep, buildLimbLimitTree(suit, kind, 1));
    EXPECT_EQ(deep.max_depth, 1);
    JointLimitTable const table{.suit = suit,
                                .arm = shallow,
                                .leg = deep,
                                .torso_pitch = k_torso_pitch_range,
                                .head_pitch = k_head_pitch_range};
    std::vector<std::byte> const bytes = serializeJointLimitTable(table);
    std::optional<JointLimitTable> const parsed =
        parseJointLimitTable(std::span<std::byte const>(bytes));
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(*parsed, table);

    std::mt19937 rng(3);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    LimbDomain const& d = limbDomain(kind);
    int shallow_allowed = 0;
    int deep_allowed = 0;
    for (int n = 0; n < 200'000; ++n) {
        LimbDirections const x{d.theta_u.min + (d.theta_u.max - d.theta_u.min) * unit(rng),
                               d.alpha_u.min + (d.alpha_u.max - d.alpha_u.min) * unit(rng),
                               180.0 * unit(rng), -180.0 + 360.0 * unit(rng)};
        bool const s = limbAllowed(shallow, x);
        bool const dp = limbAllowed(deep, x);
        if (s) ++shallow_allowed;
        if (dp) ++deep_allowed;
        if (s) {
            EXPECT_TRUE(dp) << x.theta_u << " " << x.alpha_u << " " << x.theta_v << " "
                            << x.alpha_v;
        }
    }
    std::printf("[measured] light leg sampled allowed share: depth 0 %.4f, depth 1 %.4f\n",
                shallow_allowed / 200'000.0, deep_allowed / 200'000.0);
    EXPECT_GE(deep_allowed, shallow_allowed);
}

}  // namespace
}  // namespace unbound
