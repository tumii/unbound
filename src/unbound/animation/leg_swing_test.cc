/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// animation/leg_swing.hpp against its Doxygen: the steered jet direction's key classes, the swing's
// empty and present classes, its limits and plume relation on level and leaned roots, the foot
// step and roll, the posed feet on the swung leg line, and the thigh-only no-clip bound of the
// swung core mannequin (body_motion_drive.hpp's promise C sentence). The limits are used by name.
#include "src/unbound/animation/leg_swing.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_overlap.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/held_controls.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_deg = std::numbers::pi / 180.0;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

using V = Vec3<double>;

double len(V const& v) { return std::sqrt(dot(v, v)); }

void expectVecNear(V const& expected, V const& actual, double tol) {
    EXPECT_NEAR(expected.x, actual.x, tol);
    EXPECT_NEAR(expected.y, actual.y, tol);
    EXPECT_NEAR(expected.z, actual.z, tol);
}

// --- steeredJetDirection ---

PlayerState holdingKeys(HeldControls const& held, std::uint16_t view_yaw) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_medium;
    state.live.look.held = held;
    state.live.look.view_yaw = view_yaw;
    return state;
}

std::array<std::uint16_t, 2> const k_yaws = {0, yawToQuantum(0.7)};

V viewForward(std::uint16_t yaw) {
    double const h = yawFromQuantum(yaw);
    return V{std::cos(h), std::sin(h), 0.0};
}

TEST(SteeredJetDirectionTest, NoKeysIsZero) {
    for (std::uint16_t const yaw : k_yaws) {
        V const d = steeredJetDirection(holdingKeys({}, yaw), freeHeading());
        EXPECT_EQ(d.x, 0.0);
        EXPECT_EQ(d.y, 0.0);
        EXPECT_EQ(d.z, 0.0);
    }
}

TEST(SteeredJetDirectionTest, ForwardOnlyIsTheUnitViewHeading) {
    for (std::uint16_t const yaw : k_yaws) {
        V const d = steeredJetDirection(holdingKeys({.move_forward = true}, yaw), freeHeading());
        expectVecNear(viewForward(yaw), d, 1e-12);
        EXPECT_EQ(d.z, 0.0);
    }
}

TEST(SteeredJetDirectionTest, ForwardAndRightIsAHorizontalDiagonalOfLengthSqrtTwo) {
    for (std::uint16_t const yaw : k_yaws) {
        V const d = steeredJetDirection(
            holdingKeys({.move_right = true, .move_forward = true}, yaw), freeHeading());
        EXPECT_NEAR(len(d), std::numbers::sqrt2, 1e-12);
        EXPECT_EQ(d.z, 0.0);
        V const f = viewForward(yaw);
        EXPECT_NEAR(dot(d, f), 1.0, 1e-12);
        // The right is the heading turned clockwise seen from +z.
        EXPECT_NEAR(dot(d, V{f.y, -f.x, 0.0}), 1.0, 1e-12);
    }
}

TEST(SteeredJetDirectionTest, JetHeldWithThrustZAndNoMoveKeyIsPlumb) {
    for (std::uint16_t const yaw : k_yaws) {
        for (std::int8_t const z : {std::int8_t{1}, std::int8_t{-1}}) {
            V const d = steeredJetDirection(holdingKeys({.jet_held = true, .thrust_z = z}, yaw),
                                            freeHeading());
            expectVecNear(V{0.0, 0.0, static_cast<double>(z)}, d, 0.0);
        }
    }
}

TEST(SteeredJetDirectionTest, ThrustZWithoutTheJetHeldHasNoVerticalPart) {
    for (std::uint16_t const yaw : k_yaws) {
        V const none = steeredJetDirection(holdingKeys({.thrust_z = 1}, yaw), freeHeading());
        EXPECT_EQ(none.z, 0.0);
        EXPECT_EQ(len(none), 0.0);
        V const moving = steeredJetDirection(
            holdingKeys({.move_forward = true, .thrust_z = 1}, yaw), freeHeading());
        EXPECT_EQ(moving.z, 0.0);
        expectVecNear(viewForward(yaw), moving, 1e-12);
    }
}

TEST(SteeredJetDirectionTest, OppositeKeysCancel) {
    for (std::uint16_t const yaw : k_yaws) {
        V const d = steeredJetDirection(
            holdingKeys(
                {.move_left = true, .move_right = true, .move_forward = true, .move_back = true},
                yaw),
            freeHeading());
        EXPECT_EQ(len(d), 0.0);
    }
}

TEST(SteeredJetDirectionTest, ClampedMoveRightIsTheSliceDirectionAndForwardIsIgnored) {
    Slice slice;
    slice.direction = Vec3d{0.6, 0.8, 0.0};
    MovementConstraint const clamped{slice};
    for (std::uint16_t const yaw : k_yaws) {
        V const right = steeredJetDirection(holdingKeys({.move_right = true}, yaw), clamped);
        expectVecNear(V{0.6, 0.8, 0.0}, right, 1e-12);
        V const both = steeredJetDirection(
            holdingKeys({.move_right = true, .move_forward = true}, yaw), clamped);
        expectVecNear(right, both, 0.0);
        V const forward = steeredJetDirection(holdingKeys({.move_forward = true}, yaw), clamped);
        EXPECT_EQ(len(forward), 0.0);
    }
}

TEST(SteeredJetDirectionTest, DependsOnlyOnTheHeldKeysAndTheViewYawNotOnTheBurn) {
    PlayerState state =
        holdingKeys({.move_forward = true, .jet_held = true, .thrust_z = 1}, yawToQuantum(0.7));
    V const dark = steeredJetDirection(state, freeHeading());
    state.live.body.jetting = true;
    state.live.body.jet_thrust_dir = V{0.0, 0.0, 1.0};
    state.live.body.grounded = true;
    V const lit = steeredJetDirection(state, freeHeading());
    expectVecNear(dark, lit, 0.0);
}

// --- legSwingOf ---

// The root axes of a heading `yaw` pitched by `pitch` about its right and then rolled by `roll`
// about the pitched forward (body_motion.hpp's pitch and roll).
BoneFrame rootOf(double yaw, double pitch = 0.0, double roll = 0.0) {
    V const f{std::cos(yaw), std::sin(yaw), 0.0};
    V const up{0.0, 0.0, 1.0};
    BoneFrame const level{.origin = {}, .right = cross(f, up), .forward = f, .up = up};
    return detail::rolledFrame(detail::pitchedFrame(level, pitch), roll);
}

V legDirection(LegSwing const& s, BoneFrame const& root) {
    return root.right * (std::sin(s.angle) * s.toward_right) +
           root.forward * (std::sin(s.angle) * s.toward_forward) - root.up * std::cos(s.angle);
}

constexpr double k_yaw = 0.4;

// A world direction from components along the level heading's right, forward and world up.
V along(double r, double f, double u) {
    BoneFrame const level = rootOf(k_yaw);
    return level.right * r + level.forward * f + level.up * u;
}

// The eight horizontal move directions (right, forward) at 45-degree steps.
std::array<std::pair<double, double>, 8> moveDirections() {
    std::array<std::pair<double, double>, 8> dirs{};
    for (std::size_t i = 0; i < dirs.size(); ++i) {
        double const a = static_cast<double>(i) * 45.0 * k_deg;
        dirs[i] = {std::cos(a), std::sin(a)};
    }
    return dirs;
}

void expectValidSwing(LegSwing const& s) {
    double const t = std::hypot(s.toward_right, s.toward_forward);
    if (t == 0.0) {
        EXPECT_EQ(s.angle, 0.0);
    } else {
        EXPECT_NEAR(t, 1.0, 1e-12);
    }
    EXPECT_GE(s.angle, 0.0);
    EXPECT_LE(s.angle, k_leg_swing_max + 1e-12);
    EXPECT_LE(std::abs(s.toward_right) * std::sin(s.angle), std::sin(k_leg_swing_side_max) + 1e-12);
}

TEST(LegSwingOfTest, NoHorizontalSteeringIsEmpty) {
    BoneFrame const root = rootOf(k_yaw);
    for (bool const near : {false, true}) {
        for (V const d : {V{}, V{0.0, 0.0, 1.0}, V{0.0, 0.0, -1.0}, V{1e-6, 0.0, 1.0}}) {
            EXPECT_FALSE(legSwingOf({.steer = d, .near_surface = near}, root).has_value())
                << d.x << "," << d.y << "," << d.z << " near " << near;
        }
    }
}

TEST(LegSwingOfTest, EveryDownJetIsEmpty) {
    BoneFrame const root = rootOf(k_yaw);
    for (bool const near : {false, true}) {
        for (auto const [r, f] : moveDirections()) {
            EXPECT_FALSE(
                legSwingOf({.steer = along(r, f, -1.0), .near_surface = near}, root).has_value());
            EXPECT_FALSE(
                legSwingOf({.steer = along(r, f, -0.01), .near_surface = near}, root).has_value());
        }
    }
}

TEST(LegSwingOfTest, AFlatJetNearASurfaceIsEmptyAndAwayFromItPresent) {
    BoneFrame const root = rootOf(k_yaw);
    for (auto const [r, f] : moveDirections()) {
        EXPECT_FALSE(legSwingOf({.steer = along(r, f, 0.0), .near_surface = true}, root));
        EXPECT_TRUE(legSwingOf({.steer = along(r, f, 0.0), .near_surface = false}, root));
    }
}

// `(1, 0, z)` with unit z `u`: z = u / sqrt(1 - u^2).
V withUnitZ(double u) { return V{1.0, 0.0, u / std::sqrt(1.0 - u * u)}; }

TEST(LegSwingOfTest, NearASurfaceTheLiftAwayGateSplitsAtItsMinimum) {
    BoneFrame const root = rootOf(k_yaw);
    V const below = withUnitZ(k_leg_swing_lift_away_min_z - 1e-6);
    V const above = withUnitZ(k_leg_swing_lift_away_min_z + 1e-6);
    ASSERT_LT(below.z / len(below), k_leg_swing_lift_away_min_z);
    ASSERT_GT(above.z / len(above), k_leg_swing_lift_away_min_z);
    EXPECT_FALSE(legSwingOf({.steer = below, .near_surface = true}, root).has_value());
    EXPECT_TRUE(legSwingOf({.steer = above, .near_surface = true}, root).has_value());
    EXPECT_TRUE(legSwingOf({.steer = below, .near_surface = false}, root).has_value());
}

TEST(LegSwingOfTest, EveryStraightAndDiagonalUpJetSwingsWithAndWithoutANearSurface) {
    BoneFrame const root = rootOf(k_yaw);
    for (bool const near : {false, true}) {
        for (auto const [r, f] : moveDirections()) {
            std::optional<LegSwing> const s =
                legSwingOf({.steer = along(r, f, 1.0), .near_surface = near}, root);
            ASSERT_TRUE(s.has_value()) << r << "," << f << " near " << near;
            expectValidSwing(*s);
            EXPECT_GT(s->angle, 0.0);
        }
    }
}

TEST(LegSwingOfTest, LevelRootUpJetForwardOrBackSwingsFortyFiveDegreesOppositeTheMove) {
    BoneFrame const root = rootOf(k_yaw);
    for (double const f : {1.0, -1.0}) {
        std::optional<LegSwing> const s = legSwingOf({.steer = along(0.0, f, 1.0)}, root);
        ASSERT_TRUE(s.has_value());
        EXPECT_NEAR(s->angle, 45.0 * k_deg, 1e-9);
        EXPECT_NEAR(s->toward_forward, -f, 1e-12);
        EXPECT_NEAR(s->toward_right, 0.0, 1e-12);
    }
}

TEST(LegSwingOfTest, LevelRootSidewaysJetsUpOrFlatStopAtTheSideLimit) {
    BoneFrame const root = rootOf(k_yaw);
    for (double const r : {1.0, -1.0}) {
        for (double const u : {1.0, 0.0}) {
            std::optional<LegSwing> const s = legSwingOf({.steer = along(r, 0.0, u)}, root);
            ASSERT_TRUE(s.has_value());
            EXPECT_NEAR(s->angle, k_leg_swing_side_max, 1e-9) << r << " up " << u;
            EXPECT_NEAR(s->toward_right, -r, 1e-12);
        }
    }
}

TEST(LegSwingOfTest, LevelRootFlatJetForwardOrBackStopsAtTheLargestSwing) {
    BoneFrame const root = rootOf(k_yaw);
    for (double const f : {1.0, -1.0}) {
        std::optional<LegSwing> const s = legSwingOf({.steer = along(0.0, f, 0.0)}, root);
        ASSERT_TRUE(s.has_value());
        EXPECT_NEAR(s->angle, k_leg_swing_max, 1e-9);
        EXPECT_NEAR(s->toward_forward, -f, 1e-12);
    }
}

TEST(LegSwingOfTest, LevelRootDiagonalsKeepBothLimits) {
    BoneFrame const root = rootOf(k_yaw);
    double const r = 1.0 / std::numbers::sqrt2;
    for (double const sr : {r, -r}) {
        for (double const sf : {r, -r}) {
            for (double const u : {0.0, 0.3, 1.0, 3.0}) {
                std::optional<LegSwing> const s = legSwingOf({.steer = along(sr, sf, u)}, root);
                ASSERT_TRUE(s.has_value());
                EXPECT_LE(std::abs(s->toward_right) * std::sin(s->angle),
                          std::sin(k_leg_swing_side_max) + 1e-12);
                EXPECT_LE(s->angle, k_leg_swing_max);
                expectValidSwing(*s);
            }
        }
    }
}

TEST(LegSwingOfTest, OnLeanedRootsTheLegFollowsThePlumeWhereNoLimitBinds) {
    std::array<double, 3> const leans = {-15.0 * k_deg, 0.0, 15.0 * k_deg};
    int checked = 0;
    for (double const pitch : leans) {
        for (double const roll : leans) {
            BoneFrame const root = rootOf(k_yaw, pitch, roll);
            for (auto const [r, f] : moveDirections()) {
                for (double const u : {0.5, 1.0, 2.0, 4.0}) {
                    V const d = along(r, f, u);
                    std::optional<LegSwing> const s = legSwingOf({.steer = d}, root);
                    ASSERT_TRUE(s.has_value());
                    expectValidSwing(*s);
                    bool const below_limits = s->angle < k_leg_swing_max - 1e-9 &&
                                              std::abs(s->toward_right) * std::sin(s->angle) <
                                                  std::sin(k_leg_swing_side_max) - 1e-9;
                    if (!below_limits) continue;
                    ++checked;
                    expectVecNear(d * (-1.0 / len(d)), legDirection(*s, root), 1e-9);
                }
            }
        }
    }
    EXPECT_GT(checked, 50);
}

TEST(LegSwingOfTest, AForwardLeanWithAnUpForwardJetSwingsThirtyDegreesBack) {
    BoneFrame const root = rootOf(k_yaw, 15.0 * k_deg, 0.0);
    std::optional<LegSwing> const s = legSwingOf({.steer = along(0.0, 1.0, 1.0)}, root);
    ASSERT_TRUE(s.has_value());
    EXPECT_NEAR(s->angle, 30.0 * k_deg, 1e-9);
    EXPECT_NEAR(s->toward_forward, -1.0, 1e-12);
    EXPECT_NEAR(s->toward_right, 0.0, 1e-12);
}

TEST(LegSwingOfTest, ScalingTheSteerChangesNothing) {
    BoneFrame const root = rootOf(k_yaw, 10.0 * k_deg, -5.0 * k_deg);
    for (auto const [r, f] : moveDirections()) {
        for (double const u : {0.0, 1.0}) {
            V const d = along(r, f, u);
            std::optional<LegSwing> const s = legSwingOf({.steer = d}, root);
            ASSERT_TRUE(s.has_value());
            for (double const k : {0.5, 3.0}) {
                std::optional<LegSwing> const t = legSwingOf({.steer = d * k}, root);
                ASSERT_TRUE(t.has_value());
                EXPECT_NEAR(s->angle, t->angle, 1e-12);
                EXPECT_NEAR(s->toward_right, t->toward_right, 1e-12);
                EXPECT_NEAR(s->toward_forward, t->toward_forward, 1e-12);
            }
        }
    }
}

TEST(LegSwingOfTest, ASteerAlongTheRootUpIsTheZeroSwing) {
    // A root rolled so that a horizontal-with-up jet points straight along its up: e is minus the
    // root's up, so s == 0.
    BoneFrame const root = rootOf(k_yaw, 0.0, 30.0 * k_deg);
    std::optional<LegSwing> const s = legSwingOf({.steer = root.up}, root);
    ASSERT_TRUE(s.has_value());
    EXPECT_EQ(s->toward_right, 0.0);
    EXPECT_EQ(s->toward_forward, 0.0);
    EXPECT_EQ(s->angle, 0.0);
}

// --- legSwingStep, legSwingFootRoll ---

std::vector<LegSwing> sampledSwings() {
    std::vector<LegSwing> swings;
    for (auto const [r, f] : moveDirections()) {
        for (double const a : {0.0, 10.0 * k_deg, k_leg_swing_side_max, k_leg_swing_max}) {
            swings.push_back(LegSwing{.toward_right = r, .toward_forward = f, .angle = a});
        }
    }
    return swings;
}

TEST(LegSwingStepTest, TheZeroSwingIsTheZeroStepAndRoll) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_EQ(legSwingStep(suit, LegSwing{}), FootStep{});
        EXPECT_EQ(legSwingFootRoll(LegSwing{}), 0.0);
        EXPECT_EQ(legSwingStep(suit, LegSwing{.toward_right = 1.0, .angle = 0.0}).lift, 0.0 * mm);
    }
}

TEST(LegSwingStepTest, TheStepIsTheChordOfTheRigidLegAlongTheSwingDirection) {
    for (suit::SuitType const suit : k_suits) {
        double const leg_mm = restLegLength(suit).numerical_value_in(mm);
        for (LegSwing const& s : sampledSwings()) {
            FootStep const step = legSwingStep(suit, s);
            double const r = step.right.numerical_value_in(mm);
            double const f = step.forward.numerical_value_in(mm);
            double const u = step.lift.numerical_value_in(mm);
            EXPECT_NEAR(std::sqrt(r * r + f * f + u * u), 2.0 * leg_mm * std::sin(s.angle / 2.0),
                        1e-6)
                << suit::name(suit);
            EXPECT_GE(u, 0.0);
            // The horizontal part points along `toward`.
            EXPECT_NEAR(r * s.toward_forward - f * s.toward_right, 0.0, 1e-6);
            EXPECT_GE(r * s.toward_right + f * s.toward_forward, -1e-9);
        }
    }
}

TEST(LegSwingStepTest, TheFootAxesTurnTheSoleDownTheLeg) {
    for (suit::SuitType const suit : k_suits) {
        for (double const pitch : {0.0, 12.0 * k_deg}) {
            BoneFrame const root = rootOf(k_yaw, pitch, -7.0 * k_deg);
            for (LegSwing const& s : sampledSwings()) {
                double const p = legSwingStep(suit, s).pitch;
                double const q = legSwingFootRoll(s);
                BoneFrame const foot = detail::rolledFrame(detail::pitchedFrame(root, p), q);
                expectVecNear(legDirection(s, root) * -1.0, foot.up, 1e-9);
            }
        }
    }
}

// The feet posed by the target with a swing lie on the swung leg lines from the hips.
TEST(LegSwingStepTest, ThroughTheTorsoPoseEachFootLiesOnTheSwungLegLine) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state;
        state.spawn.suit_type = suit;
        state.live.body.position = Vec3Point<ExactLength>{300 * mm, -200 * mm, 5000 * mm};
        state.live.body.grounded = false;
        V const frame = aimDirFromYawPitch(k_yaw, 0.0);
        WeaponAim const aim{.frame = frame, .target = frame * (10'000.0 * mm)};
        double const leg_mm = restLegLength(suit).numerical_value_in(mm);
        for (auto const [r, f] : moveDirections()) {
            for (double const u : {0.0, 1.0}) {
                LegSwingInput const input{.steer = along(r, f, u)};
                BodyMotion const motion =
                    bodyMotionTarget(state, aim, {}, 0.0, std::nullopt, input);
                BoneFrame const root = rootOf(k_yaw, motion.root_pitch, motion.root_roll);
                std::optional<LegSwing> const s = legSwingOf(input, root);
                ASSERT_TRUE(s.has_value());
                SkeletonPose const pose = torsoSkeletonPose(state, frame, motion);
                V const dir = legDirection(*s, root);
                for (auto const [hip, foot] :
                     {std::pair{Bone::k_left_thigh, Bone::k_left_foot},
                      std::pair{Bone::k_right_thigh, Bone::k_right_foot}}) {
                    Vec3<Length> const h = pose.bones[toUnderlying(hip)].origin;
                    Vec3<Length> const a = pose.bones[toUnderlying(foot)].origin;
                    V const expected{h.x.numerical_value_in(mm) + dir.x * leg_mm,
                                     h.y.numerical_value_in(mm) + dir.y * leg_mm,
                                     h.z.numerical_value_in(mm) + dir.z * leg_mm};
                    expectVecNear(expected,
                                  V{a.x.numerical_value_in(mm), a.y.numerical_value_in(mm),
                                    a.z.numerical_value_in(mm)},
                                  1.0);
                }
            }
        }
    }
}

// --- the swung core mannequin's self overlap (body_motion_drive.hpp, promise C sentence) ---

// The thigh-against-thigh bound per suit (mm), in k_suits order.
constexpr std::array<double, 3> k_thigh_overlap_bound_mm = {4.0, 5.0, 9.0};

// A part of a thigh: the thigh itself or the hip ball at its top.
bool upperLeg(BodyPartKind kind) {
    return kind == BodyPartKind::k_thigh || kind == BodyPartKind::k_hip_joint;
}

// Airborne at view yaw 0, the five velocities of the airborne sweep (rest and the full lean speed
// forward, back, right, left), view pitches -45 to 45 in 15-degree steps, swung by each of the
// eight flat move directions: only the two thighs (each with its hip ball) share volume, no deeper
// than the bound.
TEST(LegSwingNoClipTest, SwungLegsOverlapOnlyThighToThighWithinTheSuitsBound) {
    std::array<std::pair<double, double>, 5> const velocities = {
        std::pair{0.0, 0.0}, std::pair{1.0, 0.0}, std::pair{-1.0, 0.0}, std::pair{0.0, 1.0},
        std::pair{0.0, -1.0}};
    double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
    for (std::size_t si = 0; si < k_suits.size(); ++si) {
        suit::SuitType const suit = k_suits[si];
        double deepest = 0.0;
        for (auto const [ahead, right] : velocities) {
            for (int pitch_deg = -45; pitch_deg <= 45; pitch_deg += 15) {
                PlayerState state;
                state.spawn.suit_type = suit;
                state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
                state.live.body.grounded = false;
                state.live.look.view_pitch = pitchToQuantum(pitch_deg * k_deg);
                V const frame = aimDirFromYawPitch(0.0, pitch_deg * k_deg);
                BoneFrame const level = rootOf(0.0);
                V const v = (level.forward * ahead + level.right * right) * full;
                state.live.body.velocity = Vec3<ExactSpeed>{
                    static_cast<std::int32_t>(std::lround(v.x)) * mm / s,
                    static_cast<std::int32_t>(std::lround(v.y)) * mm / s, 0 * mm / s};
                WeaponAim const aim{.frame = frame, .target = frame * (10'000.0 * mm)};
                for (auto const [r, f] : moveDirections()) {
                    LegSwingInput const input{.steer = level.right * r + level.forward * f};
                    BodyMotion const motion =
                        bodyMotionTarget(state, aim, {}, 0.0, std::nullopt, input);
                    ASSERT_NE(motion.left_foot, bodyMotionTarget(state, aim).left_foot);
                    SkeletonPose const pose = torsoSkeletonPose(state, frame, motion);
                    std::vector<PartOverlap> const overlaps =
                        bodySelfOverlaps(state, pose, BodyLayer::k_core, 4.0);
                    BodyPartPoses const parts = bodyPartPosesOn(state, pose, BodyLayer::k_core);
                    for (PartOverlap const& o : overlaps) {
                        BodyPartPose const& a = parts.parts[o.first];
                        BodyPartPose const& b = parts.parts[o.second];
                        bool const thighs = upperLeg(a.kind) && upperLeg(b.kind) &&
                                            a.side != BodySide::k_center &&
                                            b.side != BodySide::k_center && a.side != b.side;
                        EXPECT_TRUE(thighs)
                            << suit::name(suit) << " kinds " << static_cast<int>(a.kind) << "/"
                            << static_cast<int>(b.kind) << " depth " << o.depth_mm << " velocity "
                            << ahead << "," << right << " pitch " << pitch_deg << " move " << r
                            << "," << f;
                        if (thighs) deepest = std::max(deepest, o.depth_mm);
                    }
                }
            }
        }
        std::printf("[measured] %s swung thigh overlap %.2f mm (bound %.0f mm)\n",
                    std::string(suit::name(suit)).c_str(), deepest, k_thigh_overlap_bound_mm[si]);
        EXPECT_LE(deepest, k_thigh_overlap_bound_mm[si]) << suit::name(suit);
    }
}

}  // namespace
}  // namespace unbound
