/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/arm_follow.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/arm_reach.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/gripper_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/thruster_slew.hpp"
#include "src/unbound/animation/tube_layout.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The drawn utility arm's continuity (arm_follow.hpp) and the override it feeds into armPose
// (arm_pose.hpp), from their Doxygen. Durations and rates are read through the documented
// constants and relations, never as literal figures.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

using Dirs = std::array<Vec3<double>, 3>;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr std::int64_t k_t0 = 5'000'000'000;
constexpr std::int64_t k_frame_60 = 16'666'667;

weapon::WeaponType const k_ground_mine =
    weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed, weapon::PayloadType::k_explosive);

WeaponAim const k_aim{Vec3<double>{1.0, 0.0, 0.0},
                      Vec3<Length>{10'000.0 * mm, 0.0 * mm, 1'500.0 * mm}};

TickPoint at(std::int64_t pose_ns) { return tickFromNanos(pose_ns); }

std::int64_t nanos(NanosecondI64 d) { return toNanos(d); }

Vec3Point<ExactLength> pointMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
}

/// \brief One agent and the world bits armPose reads.
struct Scene {
    PlayerState state;
    AgentPresentation presentation{};
    std::vector<FlagState> flags{};
    std::vector<FlagPresentation> flag_presentation{};
};

PlayerState armed(suit::SuitType suit, ArmItem item, weapon::WeaponType arm_weapon,
                  std::uint64_t id = 7) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.agent_id = id;
    state.spawn.team_id = 2;
    state.spawn.arm_weapon = arm_weapon;
    state.live.arm.item = item;
    return state;
}

Scene thrower(suit::SuitType suit, std::uint64_t id = 7) {
    return Scene{armed(suit, ArmItem::k_grenade, weapon::k_default_arm_throw, id)};
}

Scene placer(suit::SuitType suit) { return Scene{armed(suit, ArmItem::k_grenade, k_ground_mine)}; }

Scene weaponArm(suit::SuitType suit) {
    Scene s{armed(suit, ArmItem::k_weapon, weapon::k_default_arm_throw)};
    s.state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    return s;
}

Scene charged(Scene s, std::int64_t charge_ns) {
    s.state.live.arm.charge_ns = charge_ns * ns;
    return s;
}

/// \brief `s` `into_ns` after the release of a throw (`armMotion`'s cooldown clock).
Scene released(Scene s, std::int64_t into_ns) {
    s.state.live.arm.charge_ns = 0 * ns;
    s.state.live.arm.cooldown_remaining = armFireCooldownNs(s.state.live.arm.item) - into_ns * ns;
    return s;
}

/// \brief An enemy home flag `d_mm` ahead of the agent at the origin (agent team 2, flag team 1).
FlagState flagAhead(std::int64_t d_mm) {
    FlagState flag;
    flag.spawn.team_id = 1;
    flag.spawn.stand = pointMm(d_mm, 0, 0);
    flag.live.phase = FlagPhase::k_home;
    flag.live.position = flag.spawn.stand;
    return flag;
}

/// \brief `s` carrying a flag grabbed `grabbed_ns_before` before `pose_ns` (negative: after).
Scene carrying(Scene s, std::int64_t pose_ns, std::int64_t grabbed_ns_before) {
    s.state.live.arm.item = ArmItem::k_flag;
    FlagState flag = flagAhead(0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = s.state.spawn.agent_id;
    FlagPresentation presentation;
    presentation.grabbed_from = pointMm(900, -400, 0);
    presentation.grabbed_at = at(pose_ns - grabbed_ns_before);
    s.flags = {flag};
    s.flag_presentation = {presentation};
    return s;
}

Scene withVelocity(Scene scene, std::int32_t vx, std::int32_t vy, std::int32_t vz) {
    scene.state.live.body.velocity = Vec3<ExactSpeed>{vx * mm / s, vy * mm / s, vz * mm / s};
    return scene;
}

ArmPose poseOf(Scene const& s, std::int64_t pose_ns, BodyMotion const& motion = {}) {
    return armPose(s.state, k_aim, at(pose_ns), s.flags, motion, s.presentation,
                   s.flag_presentation);
}

BoneFrame chestOf(PlayerState const& state, BodyMotion const& motion = {}) {
    return torsoSkeletonPose(state, k_aim.frame, motion).bones[toUnderlying(Bone::k_chest)];
}

Vec3<double> mmOf(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

Vec3<double> unitOf(Vec3<double> const& v) { return v / magnitude(v); }

/// \brief `resolveArmFollow`'s `target`: the authored segment directions in the chest frame.
Dirs targetOf(Scene const& s, std::int64_t pose_ns) {
    ArmPose const p = poseOf(s, pose_ns);
    BoneFrame const q = chestOf(s.state);
    Dirs d{};
    for (std::size_t i = 0; i < 3; ++i) {
        Vec3<double> const w = unitOf(mmOf(p.joint[i + 1] - p.joint[i]));
        d[i] = {dot(w, q.right), dot(w, q.forward), dot(w, q.up)};
    }
    return d;
}

double angleBetween(Vec3<double> const& a, Vec3<double> const& b) {
    return std::atan2(magnitude(cross(a, b)), dot(a, b));
}

double largestAngle(Dirs const& a, Dirs const& b) {
    double g = 0.0;
    for (std::size_t i = 0; i < 3; ++i) g = std::max(g, angleBetween(a[i], b[i]));
    return g;
}

bool same(Dirs const& a, Dirs const& b) {
    for (std::size_t i = 0; i < 3; ++i) {
        if (a[i].x != b[i].x || a[i].y != b[i].y || a[i].z != b[i].z) return false;
    }
    return true;
}

std::optional<Dirs> resolve(ArmFollowHold& hold, Scene const& s, std::int64_t pose_ns) {
    return resolveArmFollow(hold, s.state, k_aim, at(pose_ns), s.flags, BodyMotion{},
                            s.presentation, s.flag_presentation, pose_ns);
}

double rateOf(Scene const& s, std::int64_t pose_ns) {
    return armAuthoredRate(s.state, at(pose_ns), s.flags, s.flag_presentation);
}

/// \brief `resolveArmFollow`'s `allowed` for a step from `prev` at `prev_ns` to `next` at `ns`.
double allowedStep(Scene const& prev, std::int64_t prev_ns, Scene const& next, std::int64_t ns) {
    return static_cast<double>(ns - prev_ns) * 1e-9 *
           (std::max(rateOf(prev, prev_ns), rateOf(next, ns)) + k_arm_follow_floor_rad_s);
}

/// \brief Drives `hold` off target: `from` at `k_t0`, `to` one 60 fps frame later. Returns that
///   frame's pose time.
std::int64_t driveOff(ArmFollowHold& hold, Scene const& from, Scene const& to) {
    (void)resolve(hold, from, k_t0);
    std::int64_t const ns = k_t0 + k_frame_60;
    std::optional<Dirs> const off = resolve(hold, to, ns);
    EXPECT_TRUE(off.has_value()) << "test setup: the change must leave the arm off target";
    return ns;
}

double rootSide(suit::SuitType suit) {
    return suitGeometry(suit).arm.root.right.numerical_value_in(mm) >= 0.0 ? 1.0 : -1.0;
}

// --- armPose: the override ---

std::array<Dirs, 2> const k_override_dirs = {
    Dirs{unitOf({0.3, 0.5, 0.8}), unitOf({-0.2, 0.9, 0.1}), Vec3<double>{0.0, 0.0, -1.0}},
    Dirs{Vec3<double>{0.0, 0.0, 1.0}, unitOf({1.0, -1.0, 0.5}), Vec3<double>{0.0, 1.0, 0.0}}};

std::vector<Scene> threeSegmentScenes(suit::SuitType suit) {
    std::vector<Scene> out = {thrower(suit), charged(thrower(suit), nanos(k_arm_spinup_ns) / 2),
                              charged(placer(suit), nanos(k_arm_spinup_ns)),
                              released(thrower(suit), nanos(k_arm_throw_swing_ns) / 2),
                              carrying(thrower(suit), k_t0, 1'000'000'000)};
    for (ArmItem const turret : {ArmItem::k_protector_turret, ArmItem::k_marker_turret}) {
        if (armCapacity(suit, turret) < 1) continue;
        out.push_back(Scene{armed(suit, turret, weapon::k_default_arm_throw)});
    }
    return out;
}

TEST(ArmPoseOverrideTest, ASetOverrideIsTheForwardKinematicsOfItsDirectionsFromTheAuthoredRoot) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::array<Length, 3> const lengths = detail::armSegmentLengths(suit);
        for (Scene const& s : threeSegmentScenes(suit)) {
            SCOPED_TRACE(static_cast<int>(toUnderlying(s.state.live.arm.item)));
            ArmPose const authored = poseOf(s, k_t0);
            BoneFrame const q = chestOf(s.state);
            for (Dirs const& d : k_override_dirs) {
                BodyMotion motion;
                motion.utility_arm = UtilityArmDirections{d};
                ArmPose const drawn = poseOf(s, k_t0, motion);
                EXPECT_EQ(drawn.segment_count, 3);
                EXPECT_QUANTITY_EQ(authored.joint[0].x, drawn.joint[0].x);
                EXPECT_QUANTITY_EQ(authored.joint[0].y, drawn.joint[0].y);
                EXPECT_QUANTITY_EQ(authored.joint[0].z, drawn.joint[0].z);
                for (std::size_t i = 0; i < 3; ++i) {
                    Vec3<Length> const seg = drawn.joint[i + 1] - drawn.joint[i];
                    EXPECT_QUANTITY_NEAR(lengths[i], magnitude(seg), lengths[i] * 1e-9) << i;
                    Vec3<Length> const expected = boneDirection(q, d[i]) * lengths[i];
                    EXPECT_QUANTITY_NEAR(expected.x, seg.x, 1e-6 * mm) << i;
                    EXPECT_QUANTITY_NEAR(expected.y, seg.y, 1e-6 * mm) << i;
                    EXPECT_QUANTITY_NEAR(expected.z, seg.z, 1e-6 * mm) << i;
                }
            }
        }
    }
}

TEST(ArmPoseOverrideTest, AnUnsetOverrideLeavesTheAuthoredPose) {
    for (suit::SuitType const suit : k_suits) {
        for (Scene const& s : threeSegmentScenes(suit)) {
            BodyMotion unset;
            ArmPose const a = poseOf(s, k_t0);
            ArmPose const b = poseOf(s, k_t0, unset);
            for (std::size_t j = 0; j < 4; ++j) {
                EXPECT_QUANTITY_EQ(a.joint[j].x, b.joint[j].x);
                EXPECT_QUANTITY_EQ(a.joint[j].y, b.joint[j].y);
                EXPECT_QUANTITY_EQ(a.joint[j].z, b.joint[j].z);
            }
        }
    }
}

TEST(ArmPoseOverrideTest, TheWeaponAndGrappleArmsIgnoreTheOverride) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Scene grapple{armed(suit, ArmItem::k_grapple, weapon::k_default_arm_throw)};
        for (Scene const& s : {weaponArm(suit), grapple}) {
            BodyMotion motion;
            motion.utility_arm = UtilityArmDirections{k_override_dirs[0]};
            ArmPose const authored = poseOf(s, k_t0);
            ArmPose const drawn = poseOf(s, k_t0, motion);
            EXPECT_EQ(drawn.segment_count, authored.segment_count);
            for (std::size_t j = 0; j < 4; ++j) {
                EXPECT_QUANTITY_EQ(authored.joint[j].x, drawn.joint[j].x) << j;
                EXPECT_QUANTITY_EQ(authored.joint[j].y, drawn.joint[j].y) << j;
                EXPECT_QUANTITY_EQ(authored.joint[j].z, drawn.joint[j].z) << j;
            }
        }
    }
}

TEST(ArmPoseOverrideTest, TheHeldRoundAndTheGripperFollowTheOverriddenHand) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Scene const s = charged(thrower(suit), nanos(k_arm_spinup_ns) / 2);
        BodyMotion motion;
        motion.utility_arm = UtilityArmDirections{k_override_dirs[0]};
        ArmPose const drawn = poseOf(s, k_t0, motion);
        ArmPose const authored = poseOf(s, k_t0);
        ASSERT_GT(magnitude(drawn.joint[3] - authored.joint[3]), 100.0 * mm)
            << "test setup: the override must move the hand";

        std::optional<Vec3<Length>> const round =
            heldThrowableCenter(s.state, k_aim, at(k_t0), motion);
        ASSERT_TRUE(round.has_value());
        EXPECT_QUANTITY_NEAR(drawn.joint[3].x, round->x, 1e-9 * mm);
        EXPECT_QUANTITY_NEAR(drawn.joint[3].y, round->y, 1e-9 * mm);
        EXPECT_QUANTITY_NEAR(drawn.joint[3].z, round->z, 1e-9 * mm);

        // The gripper hub lies on the arm's last segment: on the overridden one, off the
        // authored one.
        GripperPose const gripper = utilityGripperPose(s.state, k_aim, at(k_t0), {}, motion);
        auto const off_line = [&](ArmPose const& arm) {
            Vec3<double> const a = mmOf(arm.joint[2]);
            Vec3<double> const axis = unitOf(mmOf(arm.joint[3]) - a);
            Vec3<double> const rel = mmOf(gripper.hub_center) - a;
            return magnitude(rel - axis * dot(rel, axis));
        };
        EXPECT_LT(off_line(drawn), 1e-6);
        EXPECT_GT(off_line(authored), 1.0);
    }
}

// --- armAuthoredRate ---

TEST(ArmAuthoredRateTest, TheTwoSegmentArmsHaveNoAuthoredRate) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_EQ(rateOf(weaponArm(suit), k_t0), 0.0);
        Scene grapple{armed(suit, ArmItem::k_grapple, weapon::k_default_arm_throw)};
        EXPECT_EQ(rateOf(charged(grapple, nanos(k_arm_spinup_ns) / 2), k_t0), 0.0);
        EXPECT_EQ(rateOf(released(grapple, nanos(k_arm_throw_swing_ns) / 2), k_t0), 0.0);
    }
}

TEST(ArmAuthoredRateTest, APlacingWindupTurnsTwiceAsFastAsAThrowingOne) {
    for (suit::SuitType const suit : k_suits) {
        double const throwing = rateOf(charged(thrower(suit), nanos(k_arm_spinup_ns) / 3), k_t0);
        double const placing = rateOf(charged(placer(suit), nanos(k_arm_spinup_ns) / 3), k_t0);
        EXPECT_GT(throwing, 0.0);
        EXPECT_NEAR(placing, 2.0 * throwing, 1e-12 * placing);
    }
}

TEST(ArmAuthoredRateTest, TheSwingTurnsWhenThrowingAndHoldsStillWhenPlacing) {
    for (suit::SuitType const suit : k_suits) {
        std::int64_t const mid = nanos(k_arm_throw_swing_ns) / 2;
        EXPECT_GT(rateOf(released(thrower(suit), mid), k_t0), 0.0);
        EXPECT_EQ(rateOf(released(placer(suit), mid), k_t0), 0.0);
    }
}

// The return: placing per(T / 2); throwing 0 while the hand holds (up to a), then per((b - a) T)
// and per((1 - b) T), so rate times share is the same on the last three, and the boundaries fall
// on a and b.
TEST(ArmAuthoredRateTest, TheReturnTurnsAtEachSharesOwnRateWithBoundariesAtTheShares) {
    double const a = k_arm_release_hold_share;
    double const b = k_arm_return_fling_share;
    std::int64_t const swing = nanos(k_arm_throw_swing_ns);
    std::int64_t const t_ns = nanos(k_arm_throw_return_ns);
    std::int64_t const at_a = std::llround(a * static_cast<double>(t_ns));
    std::int64_t const at_b = std::llround(b * static_cast<double>(t_ns));
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        auto const into = [&](Scene const& s, std::int64_t n) { return released(s, swing + n); };
        auto const progress = [&](std::int64_t n) {
            return armMotion(into(thrower(suit), n).state).progress;
        };
        ASSERT_EQ(armMotion(into(thrower(suit), at_a - 1).state).phase, ArmPhase::k_return);
        ASSERT_LT(progress(at_a - 1), a);
        ASSERT_GE(progress(at_a + 1), a);
        ASSERT_LT(progress(at_b - 1), b);
        ASSERT_GE(progress(at_b + 1), b);

        double const first_in = rateOf(into(thrower(suit), at_a - 1), k_t0);
        double const first_start = rateOf(into(thrower(suit), 1), k_t0);
        double const mid_in = rateOf(into(thrower(suit), at_a + 1), k_t0);
        double const mid_out = rateOf(into(thrower(suit), at_b - 1), k_t0);
        double const last_in = rateOf(into(thrower(suit), at_b + 1), k_t0);
        double const last_end = rateOf(into(thrower(suit), t_ns - 1), k_t0);
        double const placing = rateOf(into(placer(suit), t_ns / 3), k_t0);

        EXPECT_EQ(first_in, 0.0);
        EXPECT_EQ(first_start, 0.0);
        EXPECT_GT(mid_in, 0.0);
        EXPECT_EQ(mid_in, mid_out);
        EXPECT_EQ(last_in, last_end);
        if (std::abs((b - a) - (1.0 - b)) > 1e-9) EXPECT_NE(mid_in, last_in);
        double const unit = mid_in * (b - a);
        EXPECT_NEAR(mid_in * (b - a), unit, 1e-9 * unit);
        EXPECT_NEAR(last_in * (1.0 - b), unit, 1e-9 * unit);
        EXPECT_NEAR(placing * 0.5, unit, 1e-9 * unit);
    }
}

TEST(ArmAuthoredRateTest, TheCarriedFlagTurnsOnlyInsideItsPullIn) {
    std::int64_t const pull_in = nanos(k_flag_pull_in_ns);
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Scene const base = thrower(suit);
        double const inside = rateOf(carrying(base, k_t0, pull_in - 1), k_t0);
        EXPECT_GT(inside, 0.0);
        EXPECT_EQ(rateOf(carrying(base, k_t0, 1), k_t0), inside);
        EXPECT_EQ(rateOf(carrying(base, k_t0, -1'000'000), k_t0), inside) << "now before the grab";
        EXPECT_EQ(rateOf(carrying(base, k_t0, pull_in), k_t0), 0.0) << "pull-in over";

        Scene never_grabbed = carrying(base, k_t0, 1);
        never_grabbed.flag_presentation.clear();
        EXPECT_EQ(rateOf(never_grabbed, k_t0), 0.0) << "default presentation";
        Scene someone_elses = carrying(base, k_t0, 1);
        someone_elses.flags[0].live.holder = base.state.spawn.agent_id + 1;
        EXPECT_EQ(rateOf(someone_elses, k_t0), 0.0) << "not this agent's flag";
    }
}

TEST(ArmAuthoredRateTest, TheReachTurnsInProportionToHorizontalSpeedWhileItsWeightIsAboveZero) {
    std::int64_t const lead = std::llround(k_flag_reach_lead_mm.numerical_value_in(mm));
    std::int64_t const grab = std::llround(k_flag_grab_radius_mm.numerical_value_in(mm));
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Scene reaching = thrower(suit);
        reaching.flags = {flagAhead(grab + lead / 2)};
        Scene out_of_reach = thrower(suit);
        out_of_reach.flags = {flagAhead(grab + lead + 100)};

        double const slow = rateOf(withVelocity(reaching, 1'000, 0, 0), k_t0);
        double const fast = rateOf(withVelocity(reaching, 1'200, 1'600, 0), k_t0);
        EXPECT_GT(slow, 0.0);
        EXPECT_NEAR(fast, 2.0 * slow, 1e-9 * fast) << "2000 mm/s horizontal against 1000";
        EXPECT_EQ(rateOf(withVelocity(reaching, 0, 0, 0), k_t0), 0.0) << "zero speed";
        EXPECT_EQ(rateOf(withVelocity(reaching, 0, 0, 3'000), k_t0), 0.0) << "vertical only";
        EXPECT_EQ(rateOf(withVelocity(out_of_reach, 3'000, 0, 0), k_t0), 0.0) << "weight 0";
    }
}

TEST(ArmAuthoredRateTest, AnIdleArmWithNothingToReachHasNoRateAndNoRateIsNegative) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_EQ(rateOf(withVelocity(thrower(suit), 4'000, 0, 0), k_t0), 0.0);
        EXPECT_EQ(rateOf(placer(suit), k_t0), 0.0);
        for (Scene const& s : threeSegmentScenes(suit)) EXPECT_GE(rateOf(s, k_t0), 0.0);
    }
}

// --- armSweepBlocked ---

Dirs keyDirs(ArmKeyframe k, suit::SuitType suit) {
    return armKeyframeDirections(k, suit, 1.0).segment;
}

/// \brief The arm raised behind the head with its forearm reaching forward past the head on side
///   `side` (+1 the root's side, -1 the other).
Dirs pastTheHead(suit::SuitType suit, double side) {
    double const x = side * rootSide(suit);
    return Dirs{unitOf({x, -0.2, 0.6}), unitOf({x, -0.2, 0.2}), Vec3<double>{0.0, 1.0, 0.0}};
}

TEST(ArmSweepBlockedTest, EqualEndsAreNeverBlocked) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = thrower(suit).state;
        SkeletonPose const torso = torsoSkeletonPose(state, k_aim.frame, {});
        for (ArmKeyframe const k : {ArmKeyframe::k_idle, ArmKeyframe::k_fling_ready,
                                    ArmKeyframe::k_flag_carry, ArmKeyframe::k_hold_in_view}) {
            EXPECT_FALSE(armSweepBlocked(state, torso, keyDirs(k, suit), keyDirs(k, suit)));
        }
        EXPECT_FALSE(armSweepBlocked(state, torso, pastTheHead(suit, 1.0), pastTheHead(suit, 1.0)));
    }
}

TEST(ArmSweepBlockedTest, IdleToFlingReadyOnOneSideOfTheBodyIsClearBothWays) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = thrower(suit).state;
        SkeletonPose const torso = torsoSkeletonPose(state, k_aim.frame, {});
        Dirs const idle = keyDirs(ArmKeyframe::k_idle, suit);
        Dirs const ready = keyDirs(ArmKeyframe::k_fling_ready, suit);
        EXPECT_FALSE(armSweepBlocked(state, torso, idle, ready)) << suit::name(suit);
        EXPECT_FALSE(armSweepBlocked(state, torso, ready, idle)) << suit::name(suit);
    }
}

TEST(ArmSweepBlockedTest, IdleToTheSwitchLiftIsClearBothWaysAtEveryMeasuredPitch) {
    for (suit::SuitType const suit : k_suits) {
        Dirs const idle = keyDirs(ArmKeyframe::k_idle, suit);
        Dirs const lift = keyDirs(ArmKeyframe::k_switch_lift, suit);
        for (double const deg : {-89.0, -60.0, -30.0, 0.0, 30.0, 60.0, 89.0}) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pitch " << deg);
            PlayerState state = thrower(suit).state;
            state.live.look.view_pitch = pitchToQuantum(deg * std::numbers::pi / 180.0);
            WeaponAim const aim = weaponAimOf(state);
            SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, {});
            EXPECT_FALSE(armSweepBlocked(state, torso, idle, lift));
            EXPECT_FALSE(armSweepBlocked(state, torso, lift, idle));
        }
    }
}

TEST(ArmSweepBlockedTest, ASweepAcrossTheHelmetIsBlockedBothWays) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = thrower(suit).state;
        SkeletonPose const torso = torsoSkeletonPose(state, k_aim.frame, {});
        Dirs const near_side = pastTheHead(suit, 1.0);
        Dirs const far_side = pastTheHead(suit, -1.0);
        EXPECT_TRUE(armSweepBlocked(state, torso, near_side, far_side)) << suit::name(suit);
        EXPECT_TRUE(armSweepBlocked(state, torso, far_side, near_side)) << suit::name(suit);
    }
}

/// \brief `armSweepBlocked` computed straight from its documented rule: every swept part at 21
///   points of every segment, for both ends and the three slerp samples.
bool referenceSweepBlocked(PlayerState const& state, SkeletonPose const& torso, Dirs const& from,
                           Dirs const& to) {
    if (same(from, to)) return false;
    suit::SuitType const suit = state.spawn.suit_type;
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    Vec3<Length> const root = restPointOn(suit, torso, Bone::k_chest, suitGeometry(suit).arm.root);
    std::array<Length, 3> const lengths = detail::armSegmentLengths(suit);
    double const radius_mm = suitGeometry(suit).arm.segment_radius.numerical_value_in(mm);
    BodyPartPoses const parts = bodyPartPosesOn(state, torso, BodyLayer::k_drawn);
    auto const depth = [&](Dirs const& d) {
        std::array<Vec3<Length>, 4> const joints =
            armForward(root, chest, ArmDirections{d}, lengths, 3);
        double deepest = -1e300;
        for (std::size_t s = 0; s < 3; ++s) {
            for (int k = 0; k < 21; ++k) {
                Vec3<Length> const p =
                    joints[s] + (joints[s + 1] - joints[s]) * (static_cast<double>(k) / 20.0);
                for (std::size_t i = 0; i < parts.count; ++i) {
                    BodyPartKind const kind = parts.parts[i].kind;
                    if (kind == BodyPartKind::k_backpack ||
                        (toUnderlying(kind) >= toUnderlying(BodyPartKind::k_shoulder_joint) &&
                         toUnderlying(kind) <= toUnderlying(BodyPartKind::k_hand))) {
                        continue;
                    }
                    deepest = std::max(deepest,
                                       radius_mm - posedBodyPartOutsideMm(state, BodyLayer::k_drawn,
                                                                          parts.parts[i], p));
                }
            }
        }
        return deepest;
    };
    double const limit = std::max({depth(from), depth(to), 0.0}) + k_arm_follow_block_mm;
    for (double const t : {0.25, 0.5, 0.75}) {
        Dirs sample{};
        for (std::size_t i = 0; i < 3; ++i) {
            sample[i] = slerpUnit(from[i], to[i], t, Vec3<double>{1.0, 0.0, 0.0});
        }
        if (depth(sample) > limit) return true;
    }
    return false;
}

TEST(ArmSweepBlockedTest, AgreesWithTheDocumentedRuleOnVariedSweeps) {
    int blocked = 0;
    int clear = 0;
    for (suit::SuitType const suit : k_suits) {
        std::vector<Dirs> ends;
        for (ArmKeyframe const k :
             {ArmKeyframe::k_idle, ArmKeyframe::k_fling_ready, ArmKeyframe::k_flag_carry,
              ArmKeyframe::k_hold_in_view, ArmKeyframe::k_switch_lift}) {
            ends.push_back(keyDirs(k, suit));
        }
        ends.push_back(pastTheHead(suit, 1.0));
        ends.push_back(pastTheHead(suit, -1.0));
        ends.push_back(
            Dirs{unitOf({0.3, 0.9, -0.2}), unitOf({-0.6, 0.7, 0.1}), unitOf({-0.9, 0.1, 0.3})});
        ends.push_back(
            Dirs{unitOf({-0.2, -0.3, -0.9}), unitOf({0.1, 0.8, -0.5}), unitOf({0.0, 1.0, 0.2})});
        for (double const deg : {-60.0, 0.0, 45.0}) {
            PlayerState state = thrower(suit).state;
            state.live.look.view_pitch = pitchToQuantum(deg * std::numbers::pi / 180.0);
            WeaponAim const aim = weaponAimOf(state);
            SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, {});
            for (Dirs const& from : ends) {
                for (Dirs const& to : ends) {
                    bool const want = referenceSweepBlocked(state, torso, from, to);
                    EXPECT_EQ(armSweepBlocked(state, torso, from, to), want)
                        << suit::name(suit) << " pitch " << deg;
                    ++(want ? blocked : clear);
                }
            }
        }
    }
    EXPECT_GT(blocked, 0);
    EXPECT_GT(clear, 0);
}

// --- resolveArmFollow ---

TEST(ResolveArmFollowTest, TheFirstCallSnapsToTheAuthoredPose) {
    for (suit::SuitType const suit : k_suits) {
        ArmFollowHold hold;
        Scene const s = charged(thrower(suit), nanos(k_arm_spinup_ns));
        EXPECT_FALSE(resolve(hold, s, k_t0).has_value());
        EXPECT_FALSE(heldArmFollow(hold, s.state.spawn.agent_id).has_value());
    }
}

TEST(ResolveArmFollowTest, AnAbruptChangeTurnsTheArmOffItsAuthoredPose) {
    for (suit::SuitType const suit : k_suits) {
        ArmFollowHold hold;
        Scene const to = charged(thrower(suit), nanos(k_arm_spinup_ns));
        std::int64_t const ns = driveOff(hold, thrower(suit), to);
        std::optional<Dirs> const held = heldArmFollow(hold, to.state.spawn.agent_id);
        ASSERT_TRUE(held.has_value());
        EXPECT_FALSE(same(*held, targetOf(to, ns)));
    }
}

TEST(ResolveArmFollowTest, TimeGoingBackwardsSnaps) {
    for (suit::SuitType const suit : k_suits) {
        ArmFollowHold hold;
        Scene const to = charged(thrower(suit), nanos(k_arm_spinup_ns));
        std::int64_t const ns = driveOff(hold, thrower(suit), to);
        EXPECT_FALSE(resolve(hold, to, ns - 1).has_value());
        EXPECT_FALSE(heldArmFollow(hold, to.state.spawn.agent_id).has_value());
    }
}

// A gap at and one ns above k_arm_follow_snap_ns both end on the authored pose: the snap by
// definition, the slew because its `allowed` there exceeds any segment angle (pi).
TEST(ResolveArmFollowTest, AGapAtAndAboveTheSnapLimitEndsOnTheAuthoredPose) {
    ASSERT_GT(static_cast<double>(k_arm_follow_snap_ns) * 1e-9 * k_arm_follow_floor_rad_s,
              std::numbers::pi);
    for (suit::SuitType const suit : k_suits) {
        Scene const to = charged(thrower(suit), nanos(k_arm_spinup_ns));
        for (std::int64_t const extra : {std::int64_t{0}, std::int64_t{1}}) {
            ArmFollowHold hold;
            std::int64_t const ns = driveOff(hold, thrower(suit), to);
            EXPECT_FALSE(resolve(hold, to, ns + k_arm_follow_snap_ns + extra).has_value()) << extra;
            EXPECT_FALSE(heldArmFollow(hold, to.state.spawn.agent_id).has_value()) << extra;
        }
    }
}

TEST(ResolveArmFollowTest, TheTwoSegmentArmIsNotFollowedAndTheNextFollowedFrameSnaps) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        ArmFollowHold hold;
        Scene const to = charged(thrower(suit), nanos(k_arm_spinup_ns));
        std::int64_t ns = driveOff(hold, thrower(suit), to);
        ns += k_frame_60;
        EXPECT_FALSE(resolve(hold, weaponArm(suit), ns).has_value());
        EXPECT_FALSE(heldArmFollow(hold, to.state.spawn.agent_id).has_value());
        // Back to a pose far from where the drawn arm was left: a snap, not a turn.
        ns += k_frame_60;
        EXPECT_FALSE(resolve(hold, thrower(suit), ns).has_value());
    }
}

// --- resolveArmFollow through a tube switch's lift ---

/// \brief A thrower of `suit` on the first tube layout state of the suit, its current slot the
///   tube slot, with no switch yet.
std::optional<Scene> tubeThrower(suit::SuitType suit) {
    for (StowSlot const slot : {StowSlot::k_small, StowSlot::k_medium}) {
        for (weapon::WeaponType const gun : tubeSlotGuns(suit, slot)) {
            std::optional<TubeLayoutState> const layout = tubeLayoutState(suit, slot, gun);
            if (!layout) continue;
            Scene s{layout->state};
            s.state.spawn.agent_id = 7;
            s.state.live.arm.item = ArmItem::k_grenade;
            s.state.spawn.arm_weapon = weapon::k_default_arm_throw;
            s.state.live.slots.current = static_cast<std::uint8_t>(layout->slot);
            return s;
        }
    }
    return std::nullopt;
}

/// \brief `s` with a fresh switch from melee to its current slot started at `start_ns`.
Scene switchingAt(Scene s, std::int64_t start_ns) {
    s.state.live.slots.switched_at = at(start_ns);
    s.presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
    return s;
}

bool lifting(Scene const& s, std::int64_t ns) {
    return tubeLiftWeight(s.state, at(ns), s.presentation) > 0.0;
}

/// \brief `resolveArmFollow`'s `allowed` with the lift term, for a step from `prev_ns` to `ns`.
double allowedLiftStep(Scene const& prev, std::int64_t prev_ns, Scene const& next,
                       std::int64_t ns) {
    double const dt = static_cast<double>(ns - prev_ns) * 1e-9;
    double const follow =
        std::max(rateOf(prev, prev_ns), rateOf(next, ns)) + k_arm_follow_floor_rad_s;
    return dt * std::max(follow, lifting(next, ns) ? k_switch_lift_turn_rad_s : 0.0);
}

constexpr double k_eps = 1e-9;

TEST(ResolveArmFollowLiftTest, TheHandTurnsIntoTheLiftAtTheLiftRateAndHoldsItThere) {
    constexpr std::int64_t k_step = 5'000'000;
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::optional<Scene> const idle = tubeThrower(suit);
        ASSERT_TRUE(idle.has_value());
        Scene const sw = switchingAt(*idle, k_t0);
        ArmFollowHold hold;
        EXPECT_FALSE(resolve(hold, *idle, k_t0).has_value());
        Dirs drawn = targetOf(*idle, k_t0);
        std::int64_t prev_ns = k_t0;
        bool reached = false;
        int engaged = 0;
        for (std::int64_t ns = k_t0 + k_step; lifting(sw, ns); ns += k_step) {
            Dirs const target = targetOf(sw, ns);
            double const allowed = allowedLiftStep(sw, prev_ns, sw, ns);
            std::optional<Dirs> const r = resolve(hold, sw, ns);
            if (!reached) {
                double const remaining = angleBetween(drawn[2], target[2]);
                if (!r) {
                    EXPECT_LE(remaining, allowed + k_eps) << "on target only within one step";
                    reached = true;
                } else {
                    ++engaged;
                    double const turned = angleBetween(drawn[2], (*r)[2]);
                    EXPECT_LE(turned, allowed + k_eps) << "at " << (ns - k_t0) << " ns";
                    if (remaining > allowed) EXPECT_NEAR(turned, allowed, k_eps);
                    for (std::size_t i = 0; i < 2; ++i) {
                        EXPECT_NEAR(angleBetween((*r)[i], target[i]), 0.0, 1e-6) << "segment " << i;
                    }
                    drawn = *r;
                }
            } else if (tubeLiftWeight(sw.state, at(ns), sw.presentation) >= 1.0) {
                EXPECT_FALSE(r.has_value()) << "held at " << (ns - k_t0) << " ns";
            }
            prev_ns = ns;
        }
        EXPECT_TRUE(reached) << "the hand reaches the lift while it lasts";
        EXPECT_GT(engaged, 1) << "a turn, not a snap";
    }
}

TEST(ResolveArmFollowLiftTest, AfterTheLiftTheHandTurnsBackAtTheFloorRateOntoTheIdlePose) {
    constexpr std::int64_t k_step = 5'000'000;
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::optional<Scene> const idle = tubeThrower(suit);
        ASSERT_TRUE(idle.has_value());
        Scene const sw = switchingAt(*idle, k_t0);
        ArmFollowHold hold;
        (void)resolve(hold, sw, k_t0);
        Dirs drawn = targetOf(sw, k_t0);
        std::int64_t prev_ns = k_t0;
        std::int64_t ns = k_t0 + k_step;
        for (; lifting(sw, ns); ns += k_step) {
            std::optional<Dirs> const r = resolve(hold, sw, ns);
            drawn = r ? *r : targetOf(sw, ns);
            prev_ns = ns;
        }
        int back_steps = 0;
        std::optional<Dirs> r;
        for (std::int64_t const end = ns + 1'000'000'000; ns < end; ns += k_step) {
            ASSERT_FALSE(lifting(sw, ns));
            Dirs const target = targetOf(sw, ns);
            double const allowed =
                static_cast<double>(ns - prev_ns) * 1e-9 *
                (std::max(rateOf(sw, prev_ns), rateOf(sw, ns)) + k_arm_follow_floor_rad_s);
            r = resolve(hold, sw, ns);
            Dirs const next = r ? *r : target;
            double const turned = angleBetween(drawn[2], next[2]);
            EXPECT_LE(turned, allowed + k_eps);
            if (r && angleBetween(drawn[2], target[2]) > allowed) {
                EXPECT_NEAR(turned, allowed, k_eps);
                ++back_steps;
            }
            drawn = next;
            prev_ns = ns;
        }
        EXPECT_GT(back_steps, 0) << "the arm turns back, it does not snap";
        EXPECT_FALSE(r.has_value());
        EXPECT_NEAR(largestAngle(drawn, targetOf(*idle, ns)), 0.0, 1e-9) << "on the idle pose";
    }
}

TEST(ResolveArmFollowLiftTest, ALiftShorterThanTheTurnTurnsBackFromWhereTheArmIsWithoutASnap) {
    constexpr std::int64_t k_step = 5'000'000;
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::optional<Scene> const idle = tubeThrower(suit);
        ASSERT_TRUE(idle.has_value());
        Scene const sw = switchingAt(*idle, k_t0);
        ArmFollowHold hold;
        (void)resolve(hold, sw, k_t0);
        std::int64_t ns = k_t0;
        std::optional<Dirs> r;
        for (int k = 0; k < 4; ++k) {
            ns += k_step;
            ASSERT_TRUE(lifting(sw, ns));
            r = resolve(hold, sw, ns);
            ASSERT_TRUE(r.has_value()) << "still turning into the lift";
        }
        Dirs const lifted = targetOf(sw, ns);
        Dirs drawn = *r;
        // The switch is called off: no gun on a path, so the lift weight is 0 at once.
        Scene const& off = *idle;
        double const lift_angle = angleBetween(targetOf(off, ns)[2], lifted[2]);
        std::int64_t const prev_ns = ns;
        ns += k_step;
        ASSERT_FALSE(lifting(off, ns));
        r = resolve(hold, off, ns);
        ASSERT_TRUE(r.has_value()) << "no snap back";
        double const allowed =
            static_cast<double>(ns - prev_ns) * 1e-9 *
            (std::max(rateOf(sw, prev_ns), rateOf(off, ns)) + k_arm_follow_floor_rad_s);
        EXPECT_LE(largestAngle(drawn, *r), allowed + k_eps);
        EXPECT_LT(angleBetween((*r)[2], targetOf(off, ns)[2]),
                  angleBetween(drawn[2], targetOf(off, ns)[2]))
            << "turning back toward idle";
        drawn = *r;
        for (std::int64_t const end = ns + 1'000'000'000; ns < end; ns += k_step) {
            r = resolve(hold, off, ns);
            if (r) drawn = *r;
            EXPECT_LT(angleBetween(targetOf(off, ns)[2], drawn[2]), lift_angle - k_eps)
                << "never reaches the lifted pose";
        }
        EXPECT_FALSE(r.has_value()) << "ends on the idle pose";
    }
}

TEST(ResolveArmFollowLiftTest, EveryStepOfASwitchStaysWithinAllowedAtTwoAndSixteenMsFrames) {
    for (std::int64_t const step : {std::int64_t{2'000'000}, std::int64_t{16'000'000}}) {
        for (suit::SuitType const suit : k_suits) {
            SCOPED_TRACE(suit::name(suit));
            std::optional<Scene> const idle = tubeThrower(suit);
            ASSERT_TRUE(idle.has_value());
            Scene const sw = switchingAt(*idle, k_t0);
            ArmFollowHold hold;
            (void)resolve(hold, sw, k_t0);
            Dirs drawn = targetOf(sw, k_t0);
            std::int64_t prev_ns = k_t0;
            int followed = 0;
            for (std::int64_t ns = k_t0 + step; ns < k_t0 + 700'000'000; ns += step) {
                std::optional<Dirs> const r = resolve(hold, sw, ns);
                Dirs const next = r ? *r : targetOf(sw, ns);
                if (r) ++followed;
                EXPECT_LE(largestAngle(drawn, next), allowedLiftStep(sw, prev_ns, sw, ns) + k_eps)
                    << step << " ns frames, at " << (ns - k_t0) << " ns";
                drawn = next;
                prev_ns = ns;
            }
            EXPECT_GT(followed, 0) << step << " ns frames";
        }
    }
}

TEST(ResolveArmFollowLiftTest, TheTwoSegmentArmIsNotFollowedDuringALift) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::optional<Scene> const idle = tubeThrower(suit);
        ASSERT_TRUE(idle.has_value());
        Scene gun = switchingAt(*idle, k_t0);
        gun.state.live.arm.item = ArmItem::k_weapon;
        gun.state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_railgun;
        ArmFollowHold hold;
        (void)resolve(hold, *idle, k_t0 - k_frame_60);
        std::int64_t const ns = k_t0 + 20'000'000;
        ASSERT_TRUE(lifting(gun, ns));
        EXPECT_FALSE(resolve(hold, gun, ns).has_value());
        EXPECT_FALSE(heldArmFollow(hold, 7).has_value());
    }
}

/// \brief Pose times of `seconds` at `fps`, from `k_t0`.
std::vector<std::int64_t> frames(double fps, double seconds) {
    std::vector<std::int64_t> out;
    int const n = static_cast<int>(seconds * fps);
    for (int k = 0; k <= n; ++k) {
        out.push_back(k_t0 + std::llround(static_cast<double>(k) * 1e9 / fps));
    }
    return out;
}

/// \brief `base` at `t` ns of an undisturbed throw or placement started at `k_t0`: the windup up to
///   the spin-up, then the release clock until the arm is idle again.
Scene undisturbed(Scene const& base, std::int64_t t) {
    std::int64_t const spinup = nanos(k_arm_spinup_ns);
    if (t <= 0) return base;
    if (t <= spinup) return charged(base, t);
    std::int64_t const into = t - spinup;
    if (into >= nanos(armFireCooldownNs(base.state.live.arm.item))) return base;
    return released(base, into);
}

TEST(ResolveArmFollowTest, AnUndisturbedThrowOrPlacementStaysOnTheAuthoredPoseAtAnyFrameRate) {
    double const seconds =
        static_cast<double>(nanos(k_arm_spinup_ns) + nanos(k_arm_throw_swing_ns) +
                            nanos(k_arm_throw_return_ns)) *
            1e-9 +
        0.2;
    for (suit::SuitType const suit : k_suits) {
        for (Scene const& base : {thrower(suit), placer(suit)}) {
            for (double const fps : {60.0, 30.0, 144.0}) {
                SCOPED_TRACE(::testing::Message()
                             << suit::name(suit) << " placing "
                             << armPlaces(base.state.live.arm.item, base.state.spawn.arm_weapon)
                             << " fps " << fps);
                ArmFollowHold hold;
                int off = 0;
                for (std::int64_t const ns : frames(fps, seconds)) {
                    if (resolve(hold, undisturbed(base, ns - k_t0), ns).has_value()) ++off;
                }
                EXPECT_EQ(off, 0);
            }
        }
    }
}

/// \brief One abrupt change: `before` up to the change, `after` from it on, at 60 fps.
struct Change {
    char const* name;
    Scene before;
    Scene after;
};

std::vector<Change> changes(suit::SuitType suit) {
    std::int64_t const half_spinup = nanos(k_arm_spinup_ns) / 2;
    Scene const winding = charged(thrower(suit), half_spinup);
    return {
        {"windup to fling-ready", thrower(suit), charged(thrower(suit), nanos(k_arm_spinup_ns))},
        {"cancelled windup", winding, thrower(suit)},
        {"carried flag lost", carrying(thrower(suit), k_t0, 1'000'000'000), thrower(suit)},
        {"flag grabbed mid-windup", winding, carrying(thrower(suit), k_t0, 0)},
        {"throw charged in a pull-in", carrying(thrower(suit), k_t0, 0),
         charged(carrying(thrower(suit), k_t0, 0), half_spinup)},
    };
}

TEST(ResolveArmFollowTest, AfterAnAbruptChangeTheArmTurnsAtMostAllowedAndSettlesOnTheAuthoredPose) {
    for (suit::SuitType const suit : k_suits) {
        for (Change const& c : changes(suit)) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " " << c.name);
            ArmFollowHold hold;
            (void)resolve(hold, c.before, k_t0);
            Dirs drawn = targetOf(c.before, k_t0);
            Scene prev = c.before;
            std::int64_t prev_ns = k_t0;
            int frames_off = 0;
            std::optional<int> settled;
            for (int k = 1; k * k_frame_60 <= k_arm_follow_snap_ns; ++k) {
                std::int64_t const ns = k_t0 + k * k_frame_60;
                std::optional<Dirs> const out = resolve(hold, c.after, ns);
                Dirs const now = out ? *out : targetOf(c.after, ns);
                double const allowed = allowedStep(prev, prev_ns, c.after, ns);
                for (std::size_t i = 0; i < 3; ++i) {
                    EXPECT_LE(angleBetween(drawn[i], now[i]), allowed + 1e-9) << k << " " << i;
                }
                if (out) {
                    ++frames_off;
                    EXPECT_FALSE(settled.has_value()) << "off target again at frame " << k;
                } else if (!settled) {
                    settled = k;
                }
                drawn = now;
                prev = c.after;
                prev_ns = ns;
            }
            EXPECT_GT(frames_off, 0) << "test setup: the change must move the arm off target";
            EXPECT_TRUE(settled.has_value());
        }
    }
}

TEST(ResolveArmFollowTest, AFixedTargetIsReachedWithinTheLargestAngleOverTheFloorRate) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Scene const from = thrower(suit);
        Scene const to = charged(thrower(suit), nanos(k_arm_spinup_ns));
        PlayerState const& st = to.state;
        SkeletonPose const torso = torsoSkeletonPose(st, k_aim.frame, {});
        ASSERT_FALSE(armSweepBlocked(st, torso, targetOf(from, k_t0), targetOf(to, k_t0)));
        double const g = largestAngle(targetOf(from, k_t0), targetOf(to, k_t0));
        ArmFollowHold hold;
        (void)resolve(hold, from, k_t0);
        std::int64_t ns = k_t0;
        while (resolve(hold, to, ns + k_frame_60).has_value()) ns += k_frame_60;
        ns += k_frame_60;
        EXPECT_LE(static_cast<double>(ns - k_t0) * 1e-9,
                  g / k_arm_follow_floor_rad_s + static_cast<double>(k_frame_60) * 1e-9);
    }
}

TEST(ResolveArmFollowTest, ASecondCallAtTheSamePoseTimeChangesNothing) {
    for (suit::SuitType const suit : k_suits) {
        ArmFollowHold hold;
        Scene const to = charged(thrower(suit), nanos(k_arm_spinup_ns));
        (void)resolve(hold, thrower(suit), k_t0);
        std::int64_t const ns = k_t0 + k_frame_60;
        std::optional<Dirs> const first = resolve(hold, to, ns);
        ASSERT_TRUE(first.has_value());
        std::optional<Dirs> const second = resolve(hold, to, ns);
        ASSERT_TRUE(second.has_value());
        EXPECT_TRUE(same(*first, *second));
        std::optional<Dirs> const held = heldArmFollow(hold, to.state.spawn.agent_id);
        ASSERT_TRUE(held.has_value());
        EXPECT_TRUE(same(*first, *held));
        // And the next frame continues as if the repeat had not happened.
        ArmFollowHold once;
        (void)resolve(once, thrower(suit), k_t0);
        (void)resolve(once, to, ns);
        std::optional<Dirs> const a = resolve(hold, to, ns + k_frame_60);
        std::optional<Dirs> const b = resolve(once, to, ns + k_frame_60);
        ASSERT_EQ(a.has_value(), b.has_value());
        if (a) EXPECT_TRUE(same(*a, *b));
    }
}

TEST(ResolveArmFollowTest, EntriesOfDifferentAgentsAreIndependent) {
    for (suit::SuitType const suit : k_suits) {
        Scene const one_idle = thrower(suit, 1);
        Scene const one_raised = charged(thrower(suit, 1), nanos(k_arm_spinup_ns));
        Scene const two_raised =
            charged(thrower(suit::SuitType::k_medium, 2), nanos(k_arm_spinup_ns));
        Scene const two_idle = thrower(suit::SuitType::k_medium, 2);

        ArmFollowHold shared;
        ArmFollowHold alone;
        for (int k = 0; k < 6; ++k) {
            std::int64_t const ns = k_t0 + k * k_frame_60;
            Scene const& one = k == 0 ? one_idle : one_raised;
            Scene const& two = k < 2 ? two_raised : two_idle;
            (void)resolve(shared, one, ns);
            std::optional<Dirs> const a = resolve(shared, two, ns);
            std::optional<Dirs> const b = resolve(alone, two, ns);
            ASSERT_EQ(a.has_value(), b.has_value()) << k;
            if (a) EXPECT_TRUE(same(*a, *b)) << k;
        }
    }
}

// The waypoint: where the direct sweep from the drawn arm to the target is blocked and a waypoint
// keyframe is clear both ways, the first step turns toward that waypoint, not the target.
TEST(ResolveArmFollowTest, ABlockedDirectSweepDetoursThroughAClearWaypoint) {
    std::int64_t const lead = std::llround(k_flag_reach_lead_mm.numerical_value_in(mm));
    std::int64_t const grab = std::llround(k_flag_grab_radius_mm.numerical_value_in(mm));
    int detours = 0;
    for (suit::SuitType const suit : k_suits) {
        std::int64_t const t_ns = nanos(k_arm_throw_return_ns);
        std::vector<Scene> starts;
        for (double const share : {0.0, k_arm_release_hold_share, 0.5}) {
            starts.push_back(released(
                thrower(suit),
                nanos(k_arm_throw_swing_ns) + std::llround(share * static_cast<double>(t_ns))));
        }
        starts.push_back(charged(thrower(suit), nanos(k_arm_spinup_ns)));
        starts.push_back(charged(placer(suit), nanos(k_arm_spinup_ns)));
        std::vector<Scene> ends;
        for (std::int64_t const d : {grab - 200, grab + lead / 4, grab + lead / 2}) {
            Scene reach = thrower(suit);
            reach.flags = {flagAhead(d)};
            ends.push_back(reach);
        }
        ends.push_back(carrying(thrower(suit), k_t0, 1'000'000'000));
        ends.push_back(thrower(suit));
        for (Scene const& from : starts) {
            for (Scene const& to : ends) {
                std::int64_t const ns = k_t0 + k_frame_60;
                Dirs const start = targetOf(from, k_t0);
                Dirs const target = targetOf(to, ns);
                PlayerState const& st = to.state;
                SkeletonPose const torso = torsoSkeletonPose(st, k_aim.frame, {});
                if (!armSweepBlocked(st, torso, start, target)) continue;
                std::vector<Dirs> clear;
                for (ArmKeyframe const k :
                     {ArmKeyframe::k_flag_carry, ArmKeyframe::k_fling_ready}) {
                    Dirs const w = keyDirs(k, suit);
                    if (!armSweepBlocked(st, torso, start, w) &&
                        !armSweepBlocked(st, torso, w, target)) {
                        clear.push_back(w);
                    }
                }
                if (clear.empty()) continue;
                double const allowed = allowedStep(from, k_t0, to, ns);
                if (largestAngle(start, target) <= allowed) continue;

                ArmFollowHold hold;
                (void)resolve(hold, from, k_t0);
                std::optional<Dirs> const out = resolve(hold, to, ns);
                ASSERT_TRUE(out.has_value());
                auto const toward = [&](Dirs const& goal) {
                    Dirs d{};
                    for (std::size_t i = 0; i < 3; ++i)
                        d[i] = slewedAxis(start[i], goal[i], allowed);
                    return d;
                };
                bool const via_clear = std::any_of(clear.begin(), clear.end(), [&](Dirs const& w) {
                    return largestAngle(toward(w), *out) < 1e-9;
                });
                EXPECT_TRUE(via_clear) << suit::name(suit);
                EXPECT_GT(largestAngle(toward(target), *out), 1e-6) << suit::name(suit);
                ++detours;
            }
        }
    }
    EXPECT_GT(detours, 0) << "test setup: no blocked sweep with a clear waypoint was staged";
}

// A new target at an unchanged pose time leaves the arm off target: the held override is the
// returned one (on_target is false only in the off-target case).
TEST(ResolveArmFollowTest, ANewTargetAtTheSamePoseTimeIsHeldAsReturned) {
    for (suit::SuitType const suit : k_suits) {
        ArmFollowHold hold;
        (void)resolve(hold, thrower(suit), k_t0);
        std::int64_t const ns = k_t0 + k_frame_60;
        EXPECT_FALSE(resolve(hold, thrower(suit), ns).has_value());
        std::optional<Dirs> const out =
            resolve(hold, charged(thrower(suit), nanos(k_arm_spinup_ns)), ns);
        ASSERT_TRUE(out.has_value()) << suit::name(suit);
        std::optional<Dirs> const held = heldArmFollow(hold, 7);
        ASSERT_TRUE(held.has_value()) << suit::name(suit);
        EXPECT_TRUE(same(*held, *out));
    }
}

// --- heldArmFollow, pruneArmFollowHold ---

TEST(HeldArmFollowTest, NoEntryOnTargetOffTargetAndInvalid) {
    for (suit::SuitType const suit : k_suits) {
        ArmFollowHold hold;
        EXPECT_FALSE(heldArmFollow(hold, 7).has_value()) << "no entry";
        (void)resolve(hold, thrower(suit), k_t0);
        EXPECT_FALSE(heldArmFollow(hold, 7).has_value()) << "on target";
        std::optional<Dirs> const off =
            resolve(hold, charged(thrower(suit), nanos(k_arm_spinup_ns)), k_t0 + k_frame_60);
        ASSERT_TRUE(off.has_value());
        std::optional<Dirs> const held = heldArmFollow(hold, 7);
        ASSERT_TRUE(held.has_value()) << "off target";
        EXPECT_TRUE(same(*held, *off));
        EXPECT_FALSE(heldArmFollow(hold, 8).has_value()) << "another agent";
        (void)resolve(hold, weaponArm(suit), k_t0 + 2 * k_frame_60);
        EXPECT_FALSE(heldArmFollow(hold, 7).has_value()) << "invalid";
    }
}

TEST(PruneArmFollowHoldTest, PruningDropsOnlyEntriesNotResolvedSinceThePreviousPrune) {
    for (suit::SuitType const suit : k_suits) {
        ArmFollowHold hold;
        Scene const idle1 = thrower(suit, 1);
        Scene const idle2 = thrower(suit, 2);
        Scene const raised1 = charged(thrower(suit, 1), nanos(k_arm_spinup_ns));
        Scene const raised2 = charged(thrower(suit, 2), nanos(k_arm_spinup_ns));
        (void)resolve(hold, idle1, k_t0);
        (void)resolve(hold, idle2, k_t0);
        pruneArmFollowHold(hold);
        std::int64_t const ns = k_t0 + k_frame_60;
        ASSERT_TRUE(resolve(hold, raised1, ns).has_value());
        ASSERT_TRUE(resolve(hold, raised2, ns).has_value());
        pruneArmFollowHold(hold);
        EXPECT_TRUE(heldArmFollow(hold, 1).has_value());
        EXPECT_TRUE(heldArmFollow(hold, 2).has_value());

        // Only agent 1 is drawn this frame: agent 2's entry goes.
        (void)resolve(hold, raised1, ns + k_frame_60);
        pruneArmFollowHold(hold);
        EXPECT_EQ(hold.count(1), 1U);
        EXPECT_EQ(hold.count(2), 0U);
        EXPECT_FALSE(heldArmFollow(hold, 2).has_value());
        // A dropped agent starts over: its next resolve is a first call.
        EXPECT_FALSE(resolve(hold, idle2, ns + 2 * k_frame_60).has_value());
    }
}

}  // namespace
}  // namespace unbound
