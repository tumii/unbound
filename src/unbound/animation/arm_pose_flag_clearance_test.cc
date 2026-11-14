#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <span>

#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/arm_reach.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// armPose's "Flag reach" body clearance clause (arm_pose.hpp) over the test grid, the continuity
// of both flag reaches, and the walk-up-and-grab smoke.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr std::uint32_t k_agent = 5;

std::array<suit::SuitType, 3> const k_suits = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                               suit::SuitType::k_heavy};

double deg(double d) { return d * std::numbers::pi_v<double> / 180.0; }

WeaponAim along(PlayerState const& state, Vec3<double> const& dir) {
    return WeaponAim{dir, eyePoint(state) + dir * k_view_aim_distance_mm};
}

// A team-2 suit with a grenade arm (it reaches for enemy flags).
PlayerState reacher(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.team_id = 2;
    state.spawn.agent_id = k_agent;
    state.live.arm.item = ArmItem::k_grenade;
    state.spawn.arm_weapon = weapon::k_default_arm_throw;
    return state;
}

// The same suit holding a flag on its arm.
PlayerState holder(suit::SuitType suit) {
    PlayerState state = reacher(suit);
    state.live.arm.item = ArmItem::k_flag;
    return state;
}

// The ground point at horizontal distance `d_mm` and height `dz_mm` from the feet (the origin),
// `bearing_deg` left of `aim`'s heading.
Vec3Point<ExactLength> pointAt(Vec3<double> const& aim, double bearing_deg, double d_mm,
                               double dz_mm) {
    detail::HeadingBasis const h = detail::headingBasis(aim);
    Vec3<double> const dir =
        h.horizontal * std::cos(deg(bearing_deg)) - h.right * std::sin(deg(bearing_deg));
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(dir.x * d_mm)),
                                  exactLengthFromMm(std::llround(dir.y * d_mm)),
                                  exactLengthFromMm(std::llround(dz_mm))};
}

// An enemy home flag standing at `base`.
FlagState homeFlag(Vec3Point<ExactLength> const& base) {
    FlagState flag;
    flag.spawn.team_id = 1;
    flag.live.phase = FlagPhase::k_home;
    flag.spawn.stand = base;
    flag.live.position = base;
    return flag;
}

// The enemy flag `k_agent` carries.
FlagState carriedFlag() {
    FlagState flag = homeFlag(Vec3Point<ExactLength>{});
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = k_agent;
    return flag;
}

// One aim and body motion of the grid.
struct Stance {
    Vec3<double> aim;
    BodyMotion motion;
};

Stance stance(PlayerState const& state, double yaw_deg, double pitch_deg, bool moved) {
    Vec3<double> const aim = aimDirFromYawPitch(deg(yaw_deg), deg(pitch_deg));
    return Stance{aim, moved ? bodyMotionTarget(state, along(state, aim)) : BodyMotion{}};
}

ArmPose approachPose(PlayerState const& state, Stance const& s, FlagState const& flag) {
    std::array<FlagState, 1> const flags{flag};
    return armPose(state, along(state, s.aim), k_now, flags, s.motion);
}

// The pose `now - grabbed_at` into the pull-in of a flag grabbed from `from`.
ArmPose pullInPose(PlayerState const& state, Stance const& s, Vec3Point<ExactLength> const& from,
                   TickPoint grabbed_at, TickPoint now) {
    std::array<FlagState, 1> const flags{carriedFlag()};
    FlagPresentation presentation;
    presentation.grabbed_from = from;
    presentation.grabbed_at = grabbed_at;
    std::array<FlagPresentation, 1> const presentations{presentation};
    return armPose(state, along(state, s.aim), now, flags, s.motion, {}, presentations);
}

// FK(k_flag_carry) at that aim and motion: a flag arm whose carried flag has no grab stamp.
ArmPose carryPose(suit::SuitType suit, Stance const& s) {
    PlayerState const state = holder(suit);
    std::array<FlagState, 1> const flags{carriedFlag()};
    return armPose(state, along(state, s.aim), k_now, flags, s.motion);
}

// The smallest clearance of the segment axes from the drawn head and jaw grown by the segment
// radius (negative inside), over 41 samples per segment.
double headMarginMm(PlayerState const& state, Stance const& s, ArmPose const& pose) {
    BodyPartPoses const body =
        bodyPartPosesOn(state, torsoSkeletonPose(state, s.aim, s.motion), BodyLayer::k_drawn);
    double const radius =
        suitGeometry(state.spawn.suit_type).arm.segment_radius.numerical_value_in(mm);
    double margin = std::numeric_limits<double>::infinity();
    for (std::size_t k = 0; k < body.count; ++k) {
        BodyPartPose const& part = body.parts[k];
        if (part.kind != BodyPartKind::k_head && part.kind != BodyPartKind::k_jaw) continue;
        for (std::size_t seg = 0; seg < pose.segment_count; ++seg) {
            for (int i = 0; i <= 40; ++i) {
                Vec3<Length> const p =
                    pose.joint[seg] + (pose.joint[seg + 1] - pose.joint[seg]) * (i / 40.0);
                margin = std::min(
                    margin, posedBodyPartOutsideMm(state, BodyLayer::k_drawn, part, p) - radius);
            }
        }
    }
    EXPECT_TRUE(std::isfinite(margin)) << "the drawn body has a head";
    return margin;
}

// The clause: no deeper inside than the carry, and not inside where the carry is outside.
void expectClearsLikeTheCarry(PlayerState const& state, Stance const& s, ArmPose const& pose) {
    double const carry = headMarginMm(state, s, carryPose(state.spawn.suit_type, s));
    EXPECT_GE(headMarginMm(state, s, pose), std::min(0.0, carry) - 1e-6);
}

double largestJointStepMm(ArmPose const& a, ArmPose const& b) {
    double largest = 0.0;
    for (std::size_t i = 0; i < 4; ++i) {
        largest = std::max(largest, magnitude(a.joint[i] - b.joint[i]).numerical_value_in(mm));
    }
    return largest;
}

void expectSameJoints(ArmPose const& expected, ArmPose const& actual, Length tol) {
    for (std::size_t i = 0; i < 4; ++i) {
        EXPECT_QUANTITY_NEAR(expected.joint[i].x, actual.joint[i].x, tol) << "joint " << i;
        EXPECT_QUANTITY_NEAR(expected.joint[i].y, actual.joint[i].y, tol) << "joint " << i;
        EXPECT_QUANTITY_NEAR(expected.joint[i].z, actual.joint[i].z, tol) << "joint " << i;
    }
}

// The grid's stances: pitches -80, -45, 0, +45 with bodyMotionTarget, and the zero motion at 0.
std::array<Stance, 5> gridStances(PlayerState const& state) {
    return {stance(state, 0.0, -80.0, true), stance(state, 0.0, -45.0, true),
            stance(state, 0.0, 0.0, true), stance(state, 0.0, 45.0, true),
            stance(state, 0.0, 0.0, false)};
}

TEST(ArmPoseFlagClearanceTest, TheApproachIsNoDeeperInTheHeadThanTheCarry) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = reacher(suit);
        for (Stance const& s : gridStances(state)) {
            for (int b = 0; b < 8; ++b) {
                for (double const dz : {-1500.0, 0.0, 1500.0}) {
                    for (double const d : {1600.0, 2250.0, 3000.0, 3750.0, 4400.0}) {
                        SCOPED_TRACE(::testing::Message()
                                     << static_cast<int>(suit) << " pitch " << s.aim.z
                                     << " bearing " << b * 45 << " dz " << dz << " d " << d);
                        expectClearsLikeTheCarry(
                            state, s,
                            approachPose(state, s, homeFlag(pointAt(s.aim, b * 45.0, d, dz))));
                    }
                }
            }
        }
    }
}

TEST(ArmPoseFlagClearanceTest, ThePullInIsNoDeeperInTheHeadThanTheCarry) {
    std::int64_t const pull_in = toNanos(k_flag_pull_in_ns);
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = holder(suit);
        for (Stance const& s : gridStances(state)) {
            for (int b = 0; b < 8; ++b) {
                for (double const dz : {-1500.0, 0.0, 1500.0}) {
                    for (double const d : {750.0, 1500.0}) {
                        for (int tenth = 0; tenth <= 10; ++tenth) {
                            TickPoint const grabbed_at = k_now - (pull_in * tenth / 10) * ns;
                            SCOPED_TRACE(::testing::Message()
                                         << static_cast<int>(suit) << " pitch " << s.aim.z
                                         << " bearing " << b * 45 << " dz " << dz << " d " << d
                                         << " tenth " << tenth);
                            expectClearsLikeTheCarry(
                                state, s,
                                pullInPose(state, s, pointAt(s.aim, b * 45.0, d, dz), grabbed_at,
                                           k_now));
                        }
                    }
                }
            }
        }
    }
}

// The approach as the flag comes from 4400 to 1501 mm: no step at 1 mm resolution is more than a
// fifth of the largest at 10 mm (no jump).
TEST(ArmPoseFlagContinuityTest, TheApproachMovesContinuouslyAsTheFlagComesCloser) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = reacher(suit);
        for (Stance const& s : {stance(state, 0.0, 0.0, true), stance(state, 0.0, -45.0, true),
                                stance(state, 0.0, 0.0, false)}) {
            for (double const bearing : {0.0, 90.0, 180.0}) {
                auto const largest_step = [&](int step_mm) {
                    double largest = 0.0;
                    ArmPose previous =
                        approachPose(state, s, homeFlag(pointAt(s.aim, bearing, 4400.0, 0.0)));
                    for (int d = 4400 - step_mm; d >= 1501; d -= step_mm) {
                        ArmPose const pose =
                            approachPose(state, s, homeFlag(pointAt(s.aim, bearing, d, 0.0)));
                        largest = std::max(largest, largestJointStepMm(previous, pose));
                        previous = pose;
                    }
                    return largest;
                };
                EXPECT_LE(largest_step(1), largest_step(10) / 5.0)
                    << static_cast<int>(suit) << " bearing " << bearing;
            }
        }
    }
}

// The pull-in drawn at 1 ms frames against 10 ms frames: no 1 ms step is more than a fifth of the
// largest 10 ms step (no jump, at the grab, inside or at the end).
TEST(ArmPoseFlagContinuityTest, ThePullInMovesContinuouslyFromTheGrabIntoTheCarry) {
    std::int64_t const pull_in = toNanos(k_flag_pull_in_ns);
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = holder(suit);
        for (Stance const& s : {stance(state, 0.0, 0.0, true), stance(state, 0.0, -45.0, true),
                                stance(state, 0.0, 0.0, false)}) {
            for (double const d : {750.0, 1500.0}) {
                Vec3Point<ExactLength> const from = pointAt(s.aim, 30.0, d, 0.0);
                auto const largest_step = [&](std::int64_t frame_ns) {
                    double largest = 0.0;
                    ArmPose previous = pullInPose(state, s, from, k_now, k_now - frame_ns * ns);
                    for (std::int64_t t = 0; t <= pull_in + frame_ns; t += frame_ns) {
                        ArmPose const pose = pullInPose(state, s, from, k_now, k_now + t * ns);
                        largest = std::max(largest, largestJointStepMm(previous, pose));
                        previous = pose;
                    }
                    return largest;
                };
                EXPECT_LE(largest_step(1'000'000), largest_step(10'000'000) / 5.0)
                    << static_cast<int>(suit) << " d " << d;
            }
        }
    }
}

// Smoke: a medium with grenades, level aim, the standing body motion, walks toward an enemy flag 30
// degrees left of ahead from 4400 to 1501 mm, grabs it and pulls it in over 300 ms in 10 ms frames,
// through armPose with the flags and flag presentations the renderer passes.
TEST(ArmPoseFlagReachSmokeTest, WalkUpGrabAndPullInStayOutOfTheHeadWithoutAJump) {
    PlayerState const walker = reacher(suit::SuitType::k_medium);
    Stance const s = stance(walker, 0.0, 0.0, true);
    ArmPose const carry = carryPose(walker.spawn.suit_type, s);

    std::array<double, 30> distances{};
    for (std::size_t i = 0; i < 29; ++i) distances[i] = 4400.0 - 100.0 * static_cast<double>(i);
    distances[29] = 1501.0;
    double largest_approach_step = 0.0;
    ArmPose last_approach{};
    bool first = true;
    for (double const d : distances) {
        ArmPose const pose = approachPose(walker, s, homeFlag(pointAt(s.aim, 30.0, d, 0.0)));
        SCOPED_TRACE(d);
        expectClearsLikeTheCarry(walker, s, pose);
        // The stand is rounded to whole mm, so at 30 degrees it is within 0.05 mm of 3000 mm and
        // the weight within 2e-5 of 1/2: the pose is the carry up to that rounding.
        if (d == 3000.0) expectSameJoints(carry, pose, 0.1 * mm);
        if (!first) {
            largest_approach_step =
                std::max(largest_approach_step, largestJointStepMm(last_approach, pose));
        }
        last_approach = pose;
        first = false;
    }

    PlayerState const grabber = holder(walker.spawn.suit_type);
    Vec3Point<ExactLength> const stand = pointAt(s.aim, 30.0, 1501.0, 0.0);
    TickPoint const grabbed_at = k_now;
    for (std::int64_t t = 0; t <= toNanos(k_flag_pull_in_ns); t += 10'000'000) {
        ArmPose const pose = pullInPose(grabber, s, stand, grabbed_at, grabbed_at + t * ns);
        SCOPED_TRACE(t);
        expectClearsLikeTheCarry(grabber, s, pose);
        if (t == 0) EXPECT_LT(largestJointStepMm(last_approach, pose), largest_approach_step);
        if (t == toNanos(k_flag_pull_in_ns)) expectSameJoints(carry, pose, 1e-9 * mm);
    }
}

// --- the flag lean (armPose's `Lean(G, k)`) ---

// The chest Q and root R armPose poses on for that stance.
struct ArmBase {
    BoneFrame chest;
    Vec3<Length> root;
};

ArmBase armBase(PlayerState const& state, Stance const& s) {
    SkeletonPose const torso = torsoSkeletonPose(state, s.aim, s.motion);
    return ArmBase{torso.bones[toUnderlying(Bone::k_chest)],
                   restPointOn(state.spawn.suit_type, torso, Bone::k_chest,
                               suitGeometry(state.spawn.suit_type).arm.root)};
}

double rootSide(suit::SuitType suit) {
    double const right = suitGeometry(suit).arm.root.right.numerical_value_in(mm);
    return right > 0.0 ? 1.0 : right < 0.0 ? -1.0 : 0.0;
}

// arm_pose.hpp's `Lean(G, k)` for the grip of a flag standing at `base`.
ArmPose leanPose(PlayerState const& state, Stance const& s, Vec3Point<ExactLength> const& base,
                 double share) {
    ArmBase const b = armBase(state, s);
    Vec3<Length> const grip = detail::standingFlagGrip(base);
    detail::FlagLean const lean =
        detail::flagLean(b.root, grip, b.chest,
                         detail::flagLeanHead(state, torsoSkeletonPose(state, s.aim, s.motion)),
                         rootSide(state.spawn.suit_type));
    ArmPose pose;
    pose.joint = detail::flagLeanJoints(
        b.root, grip, detail::armSegmentLengths(state.spawn.suit_type), b.chest, lean, share);
    return pose;
}

// The grid's bearings that put the stand at an exact whole-mm distance: left, right, behind.
constexpr std::array<double, 3> k_exact_bearings = {90.0, -90.0, 180.0};

TEST(ArmPoseFlagLeanTest, TheApproachWeightClassesRunFromTheIdleThroughTheCarryToTheFullLean) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = reacher(suit);
        for (Stance const& s : {stance(state, 0.0, 0.0, true), stance(state, 0.0, 45.0, true),
                                stance(state, 0.0, 0.0, false)}) {
            std::array<FlagState, 0> const none{};
            ArmPose const idle = armPose(state, along(state, s.aim), k_now, none, s.motion);
            ArmPose const carry = carryPose(suit, s);
            for (double const bearing : k_exact_bearings) {
                SCOPED_TRACE(::testing::Message() << static_cast<int>(suit) << " pitch " << s.aim.z
                                                  << " bearing " << bearing);
                auto const at = [&](double d) { return pointAt(s.aim, bearing, d, 0.0); };
                expectSameJoints(idle, approachPose(state, s, homeFlag(at(4500.0))), 1e-9 * mm);
                expectSameJoints(carry, approachPose(state, s, homeFlag(at(3000.0))), 1e-9 * mm);
                expectSameJoints(leanPose(state, s, at(2250.0), 0.5),
                                 approachPose(state, s, homeFlag(at(2250.0))), 1e-6 * mm);
                expectSameJoints(leanPose(state, s, at(1500.0), 1.0),
                                 approachPose(state, s, homeFlag(at(1500.0))), 1e-6 * mm);
            }
        }
    }
}

TEST(ArmPoseFlagLeanTest, ThePullInLeansBackFromTheFullLeanIntoTheCarry) {
    std::int64_t const pull_in = toNanos(k_flag_pull_in_ns);
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = holder(suit);
        for (Stance const& s : {stance(state, 0.0, 0.0, true), stance(state, 0.0, -45.0, true),
                                stance(state, 0.0, 0.0, false)}) {
            ArmPose const carry = carryPose(suit, s);
            for (double const bearing : k_exact_bearings) {
                SCOPED_TRACE(::testing::Message() << static_cast<int>(suit) << " pitch " << s.aim.z
                                                  << " bearing " << bearing);
                Vec3Point<ExactLength> const from = pointAt(s.aim, bearing, 1000.0, 0.0);
                ArmPose const full = leanPose(state, s, from, 1.0);
                expectSameJoints(full, pullInPose(state, s, from, k_now, k_now - 1'000'000 * ns),
                                 1e-6 * mm);
                expectSameJoints(full, pullInPose(state, s, from, k_now, k_now), 1e-6 * mm);
                expectSameJoints(leanPose(state, s, from, 0.5),
                                 pullInPose(state, s, from, k_now, k_now + (pull_in / 2) * ns),
                                 1e-6 * mm);
                expectSameJoints(carry,
                                 pullInPose(state, s, from, k_now, k_now + (pull_in - 1) * ns),
                                 0.01 * mm);
                expectSameJoints(carry, pullInPose(state, s, from, k_now, k_now + pull_in * ns),
                                 1e-9 * mm);
                expectSameJoints(carry,
                                 pullInPose(state, s, from, k_now, k_now + (2 * pull_in) * ns),
                                 1e-9 * mm);
            }
        }
    }
}

// The other drawn parts of the clearance clause, in its groups: the neck; the yoke and chest; the
// backpack; every remaining part but the head, the jaw and the human arm.
int otherGroup(BodyPartKind kind) {
    switch (kind) {
        case BodyPartKind::k_neck:
            return 0;
        case BodyPartKind::k_yoke:
        case BodyPartKind::k_chest:
            return 1;
        case BodyPartKind::k_backpack:
            return 2;
        case BodyPartKind::k_head:
        case BodyPartKind::k_jaw:
        case BodyPartKind::k_upper_arm:
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_forearm:
        case BodyPartKind::k_hand:
            return -1;
        default:
            return 3;
    }
}

// Per group, the smallest clearance of any segment-axis point (41 samples per segment), segment
// radius subtracted.
std::array<double, 4> otherMarginsMm(PlayerState const& state, Stance const& s,
                                     ArmPose const& pose) {
    BodyPartPoses const body =
        bodyPartPosesOn(state, torsoSkeletonPose(state, s.aim, s.motion), BodyLayer::k_drawn);
    double const radius =
        suitGeometry(state.spawn.suit_type).arm.segment_radius.numerical_value_in(mm);
    std::array<double, 4> margins{};
    margins.fill(std::numeric_limits<double>::infinity());
    for (std::size_t k = 0; k < body.count; ++k) {
        BodyPartPose const& part = body.parts[k];
        int const group = otherGroup(part.kind);
        if (group < 0) continue;
        double& margin = margins[static_cast<std::size_t>(group)];
        for (std::size_t seg = 0; seg < pose.segment_count; ++seg) {
            for (int i = 0; i <= 40; ++i) {
                Vec3<Length> const p =
                    pose.joint[seg] + (pose.joint[seg + 1] - pose.joint[seg]) * (i / 40.0);
                margin = std::min(
                    margin, posedBodyPartOutsideMm(state, BodyLayer::k_drawn, part, p) - radius);
            }
        }
    }
    return margins;
}

// The other-parts sentence: each group at least min(10 mm, the carry's clearance of it).
void expectClearsTheOtherPartsLikeTheCarry(PlayerState const& state, Stance const& s,
                                           ArmPose const& pose) {
    std::array<double, 4> const carry =
        otherMarginsMm(state, s, carryPose(state.spawn.suit_type, s));
    std::array<double, 4> const margins = otherMarginsMm(state, s, pose);
    for (std::size_t g = 0; g < 4; ++g) {
        if (!std::isfinite(carry[g])) continue;
        EXPECT_GE(margins[g], std::min(10.0, carry[g]) - 1e-6) << "group " << g;
    }
}

TEST(ArmPoseFlagClearanceTest, TheApproachKeepsClearOfTheOtherPartsLikeTheCarry) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = reacher(suit);
        for (Stance const& s : gridStances(state)) {
            for (int b = 0; b < 8; ++b) {
                for (double const dz : {-1500.0, 0.0, 1500.0}) {
                    for (double const d : {1600.0, 2250.0, 3000.0, 3750.0, 4400.0}) {
                        SCOPED_TRACE(::testing::Message()
                                     << static_cast<int>(suit) << " pitch " << s.aim.z
                                     << " bearing " << b * 45 << " dz " << dz << " d " << d);
                        expectClearsTheOtherPartsLikeTheCarry(
                            state, s,
                            approachPose(state, s, homeFlag(pointAt(s.aim, b * 45.0, d, dz))));
                    }
                }
            }
        }
    }
}

TEST(ArmPoseFlagClearanceTest, ThePullInKeepsClearOfTheOtherPartsLikeTheCarry) {
    std::int64_t const pull_in = toNanos(k_flag_pull_in_ns);
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = holder(suit);
        for (Stance const& s : gridStances(state)) {
            for (int b = 0; b < 8; ++b) {
                for (double const dz : {-1500.0, 0.0, 1500.0}) {
                    for (double const d : {750.0, 1500.0}) {
                        for (int tenth = 0; tenth <= 10; ++tenth) {
                            TickPoint const grabbed_at = k_now - (pull_in * tenth / 10) * ns;
                            SCOPED_TRACE(::testing::Message()
                                         << static_cast<int>(suit) << " pitch " << s.aim.z
                                         << " bearing " << b * 45 << " dz " << dz << " d " << d
                                         << " tenth " << tenth);
                            expectClearsTheOtherPartsLikeTheCarry(
                                state, s,
                                pullInPose(state, s, pointAt(s.aim, b * 45.0, d, dz), grabbed_at,
                                           k_now));
                        }
                    }
                }
            }
        }
    }
}

// The feature's purpose: at full reach (a flag inside the grab radius, w == 1) and level aim, the
// leaning arm's hand ends nearer the grip than the upright flagReachJoints hand where the lean
// applies, and level with it where it does not.
TEST(ArmPoseFlagLeanTest, TheLeanBringsTheHandNearerTheFlag) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = reacher(suit);
        Stance const s = stance(state, 0.0, 0.0, true);
        ArmBase const b = armBase(state, s);
        for (int bearing = -180; bearing < 180; bearing += 5) {
            Vec3Point<ExactLength> const base = pointAt(s.aim, bearing, 1400.0, 0.0);
            Vec3<Length> const grip = detail::standingFlagGrip(base);
            Vec3<Length> const upright =
                detail::flagReachJoints(b.root, grip, detail::armSegmentLengths(suit), b.chest)[3];
            double const reference = magnitude(upright - grip).numerical_value_in(mm);
            double const leaning = magnitude(approachPose(state, s, homeFlag(base)).joint[3] - grip)
                                       .numerical_value_in(mm);
            double const f = dot(grip - b.root, b.chest.forward).numerical_value_in(mm);
            double const r = dot(grip - b.root, b.chest.right).numerical_value_in(mm);
            double const sin_psi = r / std::hypot(f, r);
            SCOPED_TRACE(::testing::Message()
                         << static_cast<int>(suit) << " bearing " << bearing << " r " << r);
            if (rootSide(suit) == 0.0) {
                if (bearing == 0) {
                    EXPECT_NEAR(leaning, reference, 1e-6);
                } else if (std::abs(sin_psi) >= 0.5 || bearing == -180) {
                    EXPECT_LT(leaning, reference);
                }
            } else if (rootSide(suit) * r > 0.0 || bearing == 0) {
                EXPECT_LT(leaning, reference);
            }
        }
    }
}

// Smoke: a medium with grenades, level aim, the standing body motion, walks toward an enemy flag 60
// degrees left of ahead from 4400 to 1501 mm, grabs it and pulls it in over 300 ms in 10 ms frames,
// through armPose as the renderer calls it; every frame keeps both clearance sentences and the arm
// leans toward the flag.
TEST(ArmPoseFlagReachSmokeTest, WalkUpToAFlagOnTheLeftLeansTowardItAndPullsItIn) {
    PlayerState const walker = reacher(suit::SuitType::k_medium);
    Stance const s = stance(walker, 0.0, 0.0, true);
    ArmPose const carry = carryPose(walker.spawn.suit_type, s);
    BoneFrame const chest = armBase(walker, s).chest;

    std::array<double, 30> distances{};
    for (std::size_t i = 0; i < 29; ++i) distances[i] = 4400.0 - 100.0 * static_cast<double>(i);
    distances[29] = 1501.0;
    double largest_approach_step = 0.0;
    ArmPose last_approach{};
    bool first = true;
    for (double const d : distances) {
        ArmPose const pose = approachPose(walker, s, homeFlag(pointAt(s.aim, 60.0, d, 0.0)));
        SCOPED_TRACE(d);
        expectClearsLikeTheCarry(walker, s, pose);
        expectClearsTheOtherPartsLikeTheCarry(walker, s, pose);
        if (d == 1501.0) {
            EXPECT_LT(dot(pose.joint[1] - pose.joint[0], chest.right).numerical_value_in(mm), 0.0)
                << "segment 1 leans left, toward the flag";
        }
        if (!first) {
            largest_approach_step =
                std::max(largest_approach_step, largestJointStepMm(last_approach, pose));
        }
        last_approach = pose;
        first = false;
    }

    PlayerState const grabber = holder(walker.spawn.suit_type);
    Vec3Point<ExactLength> const stand = pointAt(s.aim, 60.0, 1501.0, 0.0);
    for (std::int64_t t = 0; t <= toNanos(k_flag_pull_in_ns); t += 10'000'000) {
        ArmPose const pose = pullInPose(grabber, s, stand, k_now, k_now + t * ns);
        SCOPED_TRACE(t);
        expectClearsLikeTheCarry(grabber, s, pose);
        expectClearsTheOtherPartsLikeTheCarry(grabber, s, pose);
        if (t == 0) EXPECT_LT(largestJointStepMm(last_approach, pose), largest_approach_step);
        if (t == toNanos(k_flag_pull_in_ns)) expectSameJoints(carry, pose, 1e-9 * mm);
    }
}

}  // namespace
}  // namespace unbound
