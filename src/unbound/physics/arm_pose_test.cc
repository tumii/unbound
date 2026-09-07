#include "src/unbound/physics/arm_pose.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <span>
#include <vector>

#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/thruster_layout.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/weapon_shape.hpp"
#include "src/unbound/physics/weapon_table.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"

// armMotion/armPose's own \detail (PLAN-visual-fidelity-weapons-arm, Design "Arm timeline" / "Arm
// body frame" / "Arm IK"). The arm's real reload (weaponSpec(k_arm_throw).fire_cooldown) and the
// swing/return durations are read symbolically throughout -- never assumed to be any particular
// millisecond figure -- so these tests hold regardless of how those tuning numbers are retuned.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

inline constexpr Length k_tol = 1e-6 * mm;

NanosecondI64 const k_reload = weaponSpec(WeaponType::k_arm_throw).fire_cooldown;

// --- armMotion ---

TEST(ArmMotionTest, AllZeroStateIsIdleAtZeroProgress) {
    PlayerState state;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_idle);
    EXPECT_DOUBLE_EQ(motion.progress, 0.0);
}

TEST(ArmMotionTest, ChargeBelowSpinupGivesWindupProportionalProgress) {
    PlayerState state;
    state.arm_charge_ns = toNanos(k_arm_spinup_ns) / 2 * ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_windup);
    EXPECT_NEAR(motion.progress, 0.5, 1e-9);
}

TEST(ArmMotionTest, ChargeAtOrPastSpinupClampsProgressToOne) {
    PlayerState at_spinup;
    at_spinup.arm_charge_ns = k_arm_spinup_ns;
    EXPECT_EQ(armMotion(at_spinup).phase, ArmPhase::k_windup);
    EXPECT_NEAR(armMotion(at_spinup).progress, 1.0, 1e-9);

    PlayerState past_spinup;
    past_spinup.arm_charge_ns = toNanos(k_arm_spinup_ns) * 2 * ns;
    EXPECT_EQ(armMotion(past_spinup).phase, ArmPhase::k_windup);
    EXPECT_NEAR(armMotion(past_spinup).progress, 1.0, 1e-9);
}

TEST(ArmMotionTest, CooldownAtReloadIsThrowAtZeroProgress) {
    PlayerState state;
    state.arm_cooldown_remaining = k_reload;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_throw);
    EXPECT_NEAR(motion.progress, 0.0, 1e-9);
}

TEST(ArmMotionTest, CooldownPastHalfTheSwingIsThrowAtHalfProgress) {
    PlayerState state;
    state.arm_cooldown_remaining = k_reload - toNanos(k_arm_throw_swing_ns) / 2 * ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_throw);
    EXPECT_NEAR(motion.progress, 0.5, 1e-9);
}

TEST(ArmMotionTest, CooldownAtTheSwingBoundaryIsReturnAtZeroProgress) {
    PlayerState state;
    state.arm_cooldown_remaining = k_reload - k_arm_throw_swing_ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_return);
    EXPECT_NEAR(motion.progress, 0.0, 1e-9);
}

TEST(ArmMotionTest, CooldownMidReturnIsReturnAtHalfProgress) {
    PlayerState state;
    state.arm_cooldown_remaining =
        k_reload - k_arm_throw_swing_ns - toNanos(k_arm_throw_return_ns) / 2 * ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_return);
    EXPECT_NEAR(motion.progress, 0.5, 1e-9);
}

TEST(ArmMotionTest, ZeroCooldownWithNoChargeIsIdle) {
    PlayerState state;
    state.arm_cooldown_remaining = 0 * ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_idle);
    EXPECT_DOUBLE_EQ(motion.progress, 0.0);
}

// PLAN-arm-alternatives: armMotion's own \brief -- the reload armMotion reads off a positive
// arm_cooldown_remaining is armFireCooldownNs(state.arm_item), not always weaponSpec(k_arm_throw)
// .fire_cooldown -- the grapple's own 1.5s cycle (k_grapple_fire_cooldown_ns), distinct from the
// grenade/protector throw cooldown every other ArmMotionTest above measures against.
TEST(ArmMotionTest, GrappleCooldownReadsTheGrapplesOwnFireCooldownNotTheArmThrowsReload) {
    ASSERT_NE(k_grapple_fire_cooldown_ns, k_reload)
        << "test setup: the grapple's own cooldown must differ from the arm throw's for this to "
           "distinguish the two";

    PlayerState at_full;
    at_full.arm_item = ArmItem::k_grapple;
    at_full.arm_cooldown_remaining = k_grapple_fire_cooldown_ns;
    ArmMotion const at_full_motion = armMotion(at_full);
    EXPECT_EQ(at_full_motion.phase, ArmPhase::k_throw);
    EXPECT_NEAR(at_full_motion.progress, 0.0, 1e-9);

    PlayerState past_swing;
    past_swing.arm_item = ArmItem::k_grapple;
    past_swing.arm_cooldown_remaining = k_grapple_fire_cooldown_ns - k_arm_throw_swing_ns;
    ArmMotion const past_swing_motion = armMotion(past_swing);
    EXPECT_EQ(past_swing_motion.phase, ArmPhase::k_return);
    EXPECT_NEAR(past_swing_motion.progress, 0.0, 1e-9);
}

// "charge wins if a cooldown is also positive."
TEST(ArmMotionTest, APositiveChargeWinsOverAPositiveCooldown) {
    PlayerState state;
    state.arm_charge_ns = toNanos(k_arm_spinup_ns) / 50 * ns;  // 2% of spinup
    state.arm_cooldown_remaining = k_reload;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_windup);
    EXPECT_NEAR(motion.progress, 0.02, 1e-9);
}

// --- armPose ---

Vec3<double> const k_world_up{0.0, 0.0, 1.0};

// Round-5 developer re-shoot correction (2055db5): the root no longer sits at the shoulder
// thrusters' raw midpoint (which lands on the capsule's own central axis, since the pair is
// mirrored left/right and their x-fraction cancels to 0) -- it keeps that midpoint's lateral
// position and height, but is pushed straight back out of the body along -heading.horizontal to
// the capsule radius plus the root joint sphere's own radius, so the sphere sits on the back
// surface instead of inside it.
Vec3<Length> expectedRoot(SuitType suit, Vec3<double> const& aim_dir) {
    Length const radius = suitRadiusMm(suit);
    Length const half_segment = (suitHeightMm(suit) - 2.0 * radius) * 0.5;
    Vec3<Length> const capsule_center{0.0 * mm, 0.0 * mm, suitHeightMm(suit) * 0.5};
    detail::HeadingBasis const heading = detail::headingBasis(aim_dir);
    std::span<ThrusterSpec const> const thrusters = thrusterLayout(suit);
    Vec3<double> const mid_fraction =
        (thrusters[1].offset_fraction + thrusters[2].offset_fraction) * 0.5;
    Length const root_joint_radius =
        k_arm_segment_radius_mm * suitOffsetScale(suit) * k_arm_root_joint_radius_scale;
    return capsule_center + heading.right * (mid_fraction.x * radius) -
           heading.horizontal * (radius + root_joint_radius) +
           k_world_up * (mid_fraction.z * half_segment);
}

Vec3<Length> expectedBodyPointUnclamped(SuitType suit, Vec3<double> const& aim_dir,
                                        Vec3<double> const& fraction) {
    detail::HeadingBasis const heading = detail::headingBasis(aim_dir);
    Vec3<Length> const root = expectedRoot(suit, aim_dir);
    Length const l = k_arm_segment_length_mm * suitOffsetScale(suit);
    return root + l * (heading.right * fraction.x + heading.horizontal * fraction.y +
                       k_world_up * fraction.z);
}

// armPose's own z-clamp (Design "Arm IK"): the hand target's z is pulled into
// [feet.z + k_arm_pose_z_margin_mm, feet.z + suitHeightMm - k_arm_pose_z_margin_mm] before the
// two-link solve. `feet.z` is 0 for every test state here (default-constructed PlayerState).
Length clampedZ(SuitType suit, Length z) {
    Length const floor = 0.0 * mm + k_arm_pose_z_margin_mm;
    Length const ceiling = 0.0 * mm + suitHeightMm(suit) - k_arm_pose_z_margin_mm;
    return std::clamp(z, floor, ceiling);
}

Vec3<Length> expectedBodyPoint(SuitType suit, Vec3<double> const& aim_dir,
                               Vec3<double> const& fraction) {
    Vec3<Length> const raw = expectedBodyPointUnclamped(suit, aim_dir, fraction);
    return {raw.x, raw.y, clampedZ(suit, raw.z)};
}

std::array<SuitType, 3> const k_suits = {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy};

// Round-5 developer re-shoot correction's own three relations (arm_pose.hpp's armPose \detail),
// pinned independently of the full formula reconstruction above so a further root retune that
// keeps these three properties -- outside the capsule, between the shoulder thrusters, at their
// height -- doesn't need a test rewrite.
TEST(ArmPoseTest, RootSitsOutsideTheCapsuleBetweenTheShoulderThrustersAtTheirHeight) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (SuitType suit : k_suits) {
        PlayerState state;
        state.suit_type = suit;
        ArmPose const pose = armPose(state, aim);

        Length const radius = suitRadiusMm(suit);
        Length const half_segment = (suitHeightMm(suit) - 2.0 * radius) * 0.5;
        Vec3<Length> const capsule_center{0.0 * mm, 0.0 * mm, suitHeightMm(suit) * 0.5};
        detail::HeadingBasis const heading = detail::headingBasis(aim);
        std::span<ThrusterSpec const> const thrusters = thrusterLayout(suit);
        Vec3<double> const mid_fraction =
            (thrusters[1].offset_fraction + thrusters[2].offset_fraction) * 0.5;
        Length const root_joint_radius =
            k_arm_segment_radius_mm * suitOffsetScale(suit) * k_arm_root_joint_radius_scale;

        Vec3<Length> const from_center = pose.root - capsule_center;

        // "dot(root - capsule_center, -heading.horizontal) == radius + root_joint_radius exactly
        // (on the back surface plus the joint sphere's own radius, never inside it)."
        EXPECT_QUANTITY_NEAR(radius + root_joint_radius, dot(from_center, -heading.horizontal),
                             k_tol)
            << static_cast<int>(suit);

        // Lateral position is the shoulder thrusters' own averaged x-fraction, data-driven off
        // thrusterLayout -- not a hardcoded 0, even though the mirrored pair cancels it out today.
        EXPECT_QUANTITY_NEAR(mid_fraction.x * radius, dot(from_center, heading.right), k_tol)
            << static_cast<int>(suit);

        // Height matches the thrusters' own z-fraction.
        EXPECT_QUANTITY_NEAR(mid_fraction.z * half_segment, dot(from_center, k_world_up), k_tol)
            << static_cast<int>(suit);
    }
}

TEST(ArmPoseTest, IdleHandMatchesTheIdleFractionFormula) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (SuitType suit : k_suits) {
        PlayerState state;
        state.suit_type = suit;
        ArmPose const pose = armPose(state, aim);
        Vec3<Length> const expected = expectedBodyPoint(suit, aim, k_arm_hand_idle_fraction);
        EXPECT_QUANTITY_NEAR(expected.x, pose.hand.x, k_tol) << static_cast<int>(suit);
        EXPECT_QUANTITY_NEAR(expected.y, pose.hand.y, k_tol) << static_cast<int>(suit);
        EXPECT_QUANTITY_NEAR(expected.z, pose.hand.z, k_tol) << static_cast<int>(suit);
    }
}

TEST(ArmPoseTest, WindupHandAtFullChargeMatchesTheWindupFractionFormula) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (SuitType suit : k_suits) {
        PlayerState state;
        state.suit_type = suit;
        state.arm_charge_ns = k_arm_spinup_ns;  // progress clamps to exactly 1
        ArmPose const pose = armPose(state, aim);
        Vec3<Length> const expected = expectedBodyPoint(suit, aim, k_arm_hand_windup_fraction);
        EXPECT_QUANTITY_NEAR(expected.x, pose.hand.x, k_tol) << static_cast<int>(suit);
        EXPECT_QUANTITY_NEAR(expected.y, pose.hand.y, k_tol) << static_cast<int>(suit);
        EXPECT_QUANTITY_NEAR(expected.z, pose.hand.z, k_tol) << static_cast<int>(suit);
    }
}

// The throw phase's own progress-1 endpoint and the return phase's progress-0 endpoint are the
// same instant (elapsed == swing) and the same formula value (release_hand); testing the
// return-side boundary (progress exactly 0, an exact equality) exercises the identical
// "k_throw at progress 1 == throwOrigin, z-clamped" invariant the header documents. throwOrigin
// itself is not suit-height-bounded (it is an independent eye-frame offset), so the release hand
// only matches it exactly on x/y; z goes through the same clamp as every other keyframe (round-2
// art-critic finding: an unclamped release could put the hand above the head for a steep aim).
// For the two vertical aims, `throwOrigin` (built off its own `aimBasis`, distinct from the arm's
// `headingBasis`) sits farther than `2L` from `root` for every suit (`root_pos`/`throwOrigin` use
// unrelated fallback bases for a near-vertical aim, per each one's own doc) -- `headingBasis`'s
// own near-vertical carve-out (`PoseIsFiniteForAVerticalAim`) applies here too, so those two aims
// instead pin `armPose`'s own documented far-target invariant: pulled onto the sphere of radius
// `2L` around `root`, in the raw (unclamped) target's own direction.
TEST(ArmPoseTest, HandAtTheThrowReleaseBoundaryEqualsThrowOriginXyAndClampedZ) {
    std::array<Vec3<double>, 4> const horizontal_aims = {
        Vec3<double>{1.0, 0.0, 0.0},
        Vec3<double>{-1.0, 0.0, 0.0},
        Vec3<double>{0.0, 1.0, 0.0},
        Vec3<double>{0.0, -1.0, 0.0},
    };
    for (SuitType suit : k_suits) {
        for (Vec3<double> const& aim : horizontal_aims) {
            PlayerState state;
            state.suit_type = suit;
            state.arm_cooldown_remaining = k_reload - k_arm_throw_swing_ns;
            ASSERT_EQ(armMotion(state).phase, ArmPhase::k_return);
            ASSERT_NEAR(armMotion(state).progress, 0.0, 1e-9);

            ArmPose const pose = armPose(state, aim);
            Vec3<Length> const expected = throwOrigin(state, aim);
            EXPECT_QUANTITY_NEAR(expected.x, pose.hand.x, k_tol)
                << static_cast<int>(suit) << " aim=(" << aim.x << "," << aim.y << "," << aim.z
                << ")";
            EXPECT_QUANTITY_NEAR(expected.y, pose.hand.y, k_tol);
            EXPECT_QUANTITY_NEAR(clampedZ(suit, expected.z), pose.hand.z, k_tol);
        }
    }
}

TEST(ArmPoseTest, HandAtTheThrowReleaseBoundaryIsPulledOntoTheReachSphereForAVerticalAim) {
    std::array<Vec3<double>, 2> const vertical_aims = {
        Vec3<double>{0.0, 0.0, 1.0},
        Vec3<double>{0.0, 0.0, -1.0},
    };
    for (SuitType suit : k_suits) {
        Length const l = k_arm_segment_length_mm * suitOffsetScale(suit);
        for (Vec3<double> const& aim : vertical_aims) {
            PlayerState state;
            state.suit_type = suit;
            state.arm_cooldown_remaining = k_reload - k_arm_throw_swing_ns;
            ArmPose const pose = armPose(state, aim);
            Vec3<Length> const root = expectedRoot(suit, aim);
            Vec3<Length> const raw_target = throwOrigin(state, aim);
            // armPose's own z-clamp runs before the 2L reach clamp -- the direction the hand is
            // pulled onto the reach sphere along is off the z-clamped target, not the fully raw
            // one.
            Vec3<Length> const z_clamped_target{raw_target.x, raw_target.y,
                                                clampedZ(suit, raw_target.z)};

            Length const target_distance = magnitude(z_clamped_target - root);
            ASSERT_GT(target_distance, 2.0 * l)
                << static_cast<int>(suit) << ": test setup expects this aim to be unreachable";

            EXPECT_QUANTITY_NEAR(2.0 * l, magnitude(pose.hand - root), 1e-3 * mm)
                << static_cast<int>(suit);
            Vec3<double> const expected_dir = normalized(z_clamped_target - root);
            Vec3<double> const actual_dir = normalized(pose.hand - root);
            EXPECT_NEAR(expected_dir.x, actual_dir.x, 1e-6) << static_cast<int>(suit);
            EXPECT_NEAR(expected_dir.y, actual_dir.y, 1e-6) << static_cast<int>(suit);
            EXPECT_NEAR(expected_dir.z, actual_dir.z, 1e-6) << static_cast<int>(suit);
        }
    }
}

// |elbow - root| == |hand - elbow| == L (1e-6 relative) across every phase, for every suit --
// every hand target this timeline ever produces is documented to be within reach (<= 2L), so the
// clamp never engages and both segment lengths hold exactly.
TEST(ArmPoseTest, BothSegmentLengthsHoldInEveryPhase) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (SuitType suit : k_suits) {
        PlayerState base;
        base.suit_type = suit;
        Length const l = k_arm_segment_length_mm * suitOffsetScale(suit);

        std::array<PlayerState, 5> states;
        states[0] = base;  // idle
        states[1] = base;
        states[1].arm_charge_ns = toNanos(k_arm_spinup_ns) / 4 * ns;  // windup, progress 0.25
        states[2] = base;
        states[2].arm_cooldown_remaining = k_reload - toNanos(k_arm_throw_swing_ns) * 3 / 4 * ns;
        // throw, progress 0.75
        states[3] = base;
        states[3].arm_cooldown_remaining =
            k_reload - k_arm_throw_swing_ns - toNanos(k_arm_throw_return_ns) / 4 * ns;
        // return, progress 0.25
        states[4] = base;
        states[4].arm_cooldown_remaining = k_reload - k_arm_throw_swing_ns;  // return, progress 0

        for (PlayerState const& state : states) {
            ArmPose const pose = armPose(state, aim);
            Length const root_to_elbow = magnitude(pose.elbow - pose.root);
            Length const elbow_to_hand = magnitude(pose.hand - pose.elbow);
            Length const root_to_hand = magnitude(pose.hand - pose.root);
            EXPECT_QUANTITY_NEAR(l, root_to_elbow, 1e-3 * mm)
                << static_cast<int>(suit) << " phase=" << static_cast<int>(armMotion(state).phase);
            EXPECT_QUANTITY_NEAR(l, elbow_to_hand, 1e-3 * mm)
                << static_cast<int>(suit) << " phase=" << static_cast<int>(armMotion(state).phase);
            EXPECT_LE(root_to_hand, 2.0 * l);
        }
    }
}

TEST(ArmPoseTest, PoseIsFiniteForAVerticalAim) {
    PlayerState state;
    state.suit_type = SuitType::k_medium;
    Vec3<double> const aim{0.0, 0.0, 1.0};
    ArmPose const pose = armPose(state, aim);
    EXPECT_TRUE(std::isfinite(pose.root.x.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.root.y.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.root.z.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.elbow.x.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.elbow.y.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.elbow.z.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.hand.x.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.hand.y.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.hand.z.numerical_value_in(mm)));
}

TEST(ArmPoseTest, SegmentRadiusScalesWithSuitOffset) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (SuitType suit : k_suits) {
        PlayerState state;
        state.suit_type = suit;
        ArmPose const pose = armPose(state, aim);
        EXPECT_QUANTITY_NEAR(k_arm_segment_radius_mm * suitOffsetScale(suit), pose.segment_radius,
                             k_tol);
    }
}

// Round-2 art-critic finding: the windup/return swing put the hand below the feet (into the
// ground), and the idle elbow sat at ankle height, "a full-height hairpin" reaching well past
// the suit's own silhouette. Round-3 developer correction tightens the lateral bound further --
// "fold back TIGHTLY... so the silhouette is barely changed" and "the throw goes OVER the
// shoulder, never out to the side, never broadening the silhouette laterally": the FOLDED idle
// pose stays within the suit's own RADIUS (plus a small margin) of `root` along the heading's
// own `right` axis. Round-4 developer correction (2026-09-07 playtest) moved `root` onto the
// midpoint of the shoulder thrusters ("origin between the shoulder thrusters") rather than the
// old formula's own flat 400mm sideways nudge, which happened to sit close to `throwOrigin`'s
// own lateral reach; with the new root, the ACTIVE swing (windup/throw/return, which targets
// `throwOrigin` -- itself unrelated to any arm constant, scaling with suit size like every other
// eye-frame offset) legitimately reaches further from `root` than the idle fold does. Pins the
// resulting bound for every phase, at a spread of progress values, for every suit: both `hand`
// and `elbow` stay within [feet.z, feet.z + suitHeightMm] always, within suitRadiusMm(suit) +
// margin of `root` laterally while idle (the tight fold), and within
// `suitRadiusMm(suit) * k_swing_lateral_scale` laterally while actively winding up, throwing or
// returning (the swing toward/from `throwOrigin`).
TEST(ArmPoseTest, HandAndElbowStayWithinTheSuitsOwnBoxInEveryPhase) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    Length const k_lateral_margin = 50.0 * mm;
    double const k_swing_lateral_scale = 2.05;
    for (SuitType suit : k_suits) {
        Length const feet_z = 0.0 * mm;
        Length const head_z = feet_z + suitHeightMm(suit);
        Length const idle_lateral_bound = suitRadiusMm(suit) + k_lateral_margin;
        Length const swing_lateral_bound = suitRadiusMm(suit) * k_swing_lateral_scale;
        detail::HeadingBasis const heading = detail::headingBasis(aim);

        NanosecondI64 const swing = k_arm_throw_swing_ns;
        NanosecondI64 const ret = k_arm_throw_return_ns;
        std::array<double, 5> const fractions = {0.0, 0.25, 0.5, 0.75, 1.0};

        std::vector<PlayerState> states;
        for (double frac : fractions) {
            PlayerState idle_progress_is_always_zero;
            idle_progress_is_always_zero.suit_type = suit;
            states.push_back(idle_progress_is_always_zero);  // idle, every entry identical

            auto const scaled_nanos = [](NanosecondI64 total, double fraction) {
                return static_cast<std::int64_t>(std::llround(toNanos(total) * fraction)) * ns;
            };

            PlayerState windup;
            windup.suit_type = suit;
            windup.arm_charge_ns =
                std::max<NanosecondI64>(scaled_nanos(k_arm_spinup_ns, frac), 1 * ns);
            states.push_back(windup);

            PlayerState throw_state;
            throw_state.suit_type = suit;
            throw_state.arm_cooldown_remaining = k_reload - scaled_nanos(swing, frac);
            states.push_back(throw_state);

            PlayerState return_state;
            return_state.suit_type = suit;
            return_state.arm_cooldown_remaining = k_reload - swing - scaled_nanos(ret, frac);
            states.push_back(return_state);
        }

        for (PlayerState const& state : states) {
            ArmPose const pose = armPose(state, aim);
            ArmMotion const motion = armMotion(state);
            auto const lateral = [&](Vec3<Length> const& p) {
                return dot(p - pose.root, heading.right);
            };
            EXPECT_GE(pose.hand.z, feet_z)
                << static_cast<int>(suit) << " phase=" << static_cast<int>(motion.phase);
            EXPECT_LE(pose.hand.z, head_z)
                << static_cast<int>(suit) << " phase=" << static_cast<int>(motion.phase);
            EXPECT_GE(pose.elbow.z, feet_z)
                << static_cast<int>(suit) << " phase=" << static_cast<int>(motion.phase);
            EXPECT_LE(pose.elbow.z, head_z)
                << static_cast<int>(suit) << " phase=" << static_cast<int>(motion.phase);
            Length const lateral_bound =
                motion.phase == ArmPhase::k_idle ? idle_lateral_bound : swing_lateral_bound;
            EXPECT_LE(mp_units::abs(lateral(pose.hand)), lateral_bound)
                << static_cast<int>(suit) << " phase=" << static_cast<int>(motion.phase);
            EXPECT_LE(mp_units::abs(lateral(pose.elbow)), lateral_bound)
                << static_cast<int>(suit) << " phase=" << static_cast<int>(motion.phase);
        }
    }
}

// Round-3 developer correction: "idle first segment pointing down along the back, second segment
// pointing up" -- the idle fold's own elbow sits below the root (the root-to-elbow segment points
// down) and the idle hand sits above the elbow (the elbow-to-hand segment points back up), for
// every suit.
TEST(ArmPoseTest, IdleElbowIsBelowTheRootAndIdleHandIsAboveTheElbow) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (SuitType suit : k_suits) {
        PlayerState state;
        state.suit_type = suit;
        ASSERT_EQ(armMotion(state).phase, ArmPhase::k_idle);
        ArmPose const pose = armPose(state, aim);
        EXPECT_LT(pose.elbow.z, pose.root.z) << static_cast<int>(suit);
        EXPECT_GT(pose.hand.z, pose.elbow.z) << static_cast<int>(suit);
    }
}

// armPose's own \detail: "k_throw is a quadratic Bezier in progress from the windup keyframe
// through root + L * k_arm_throw_arc_apex_fraction to throwOrigin(state, aim_dir) at progress 1".
// The two endpoints (progress 0 and 1) are already exercised elsewhere (windup-at-full-charge and
// the throw/return release boundary); this pins an INTERIOR progress against the documented
// three-point quadratic blend itself, the curve shape rather than just its endpoints.
TEST(ArmPoseTest, ThrowHandAtInteriorProgressFollowsTheDocumentedQuadraticBezier) {
    std::array<Vec3<double>, 3> const aims = {
        Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.0, 1.0, 0.0}, Vec3<double>{0.0, 0.0, 1.0}};
    double const p = 0.35;
    NanosecondI64 const elapsed =
        static_cast<std::int64_t>(std::llround(toNanos(k_arm_throw_swing_ns) * p)) * ns;

    for (SuitType suit : k_suits) {
        for (Vec3<double> const& aim : aims) {
            PlayerState state;
            state.suit_type = suit;
            state.arm_cooldown_remaining = k_reload - elapsed;

            ArmMotion const motion = armMotion(state);
            ASSERT_EQ(motion.phase, ArmPhase::k_throw);
            ASSERT_NEAR(motion.progress, p, 1e-6);

            Vec3<Length> const windup_hand =
                expectedBodyPointUnclamped(suit, aim, k_arm_hand_windup_fraction);
            Vec3<Length> const apex =
                expectedBodyPointUnclamped(suit, aim, k_arm_throw_arc_apex_fraction);
            Vec3<Length> const release_hand = throwOrigin(state, aim);

            double const q = motion.progress;
            double const w0 = (1.0 - q) * (1.0 - q);
            double const w1 = 2.0 * (1.0 - q) * q;
            double const w2 = q * q;
            Vec3<Length> const expected_unclamped =
                windup_hand * w0 + apex * w1 + release_hand * w2;
            Length const expected_z = clampedZ(suit, expected_unclamped.z);

            ArmPose const pose = armPose(state, aim);
            EXPECT_QUANTITY_NEAR(expected_unclamped.x, pose.hand.x, k_tol)
                << static_cast<int>(suit) << " aim=(" << aim.x << "," << aim.y << "," << aim.z
                << ")";
            EXPECT_QUANTITY_NEAR(expected_unclamped.y, pose.hand.y, k_tol);
            EXPECT_QUANTITY_NEAR(expected_z, pose.hand.z, k_tol);
        }
    }
}

// 2026-09-07 developer finding ("the arm should not clip the player", k_arm_segment_length_mm
// shrunk from 600mm to 400mm alongside the keyframe/hint retune) -- armPose's own \detail: for
// every suit and every aim direction with a well-defined horizontal component, elbow and hand --
// and every point along the root-elbow and elbow-hand segments -- stay at least
// suitRadiusMm(suit) + segment_radius from the capsule's own (vertical) axis, for every phase and
// progress. Verified over the four horizontal cardinal aims, a spread of phase progress values,
// for every suit -- a relation off the header's own constants, never a pinned distance.
TEST(ArmPoseTest, EverySegmentPointStaysOutsideTheCapsuleForEveryPhaseAndCardinalAim) {
    std::array<Vec3<double>, 4> const horizontal_aims = {
        Vec3<double>{1.0, 0.0, 0.0},
        Vec3<double>{-1.0, 0.0, 0.0},
        Vec3<double>{0.0, 1.0, 0.0},
        Vec3<double>{0.0, -1.0, 0.0},
    };
    std::array<double, 5> const fractions = {0.0, 0.25, 0.5, 0.75, 1.0};
    NanosecondI64 const swing = k_arm_throw_swing_ns;
    NanosecondI64 const ret = k_arm_throw_return_ns;

    auto const scaled_nanos = [](NanosecondI64 total, double fraction) {
        return static_cast<std::int64_t>(std::llround(toNanos(total) * fraction)) * ns;
    };

    // feet.x/feet.y are 0 for every default-position state below, so the capsule's own vertical
    // axis is the world z-axis through the origin -- distance from it ignores z entirely.
    auto const axis_distance = [](Vec3<Length> const& p) {
        return magnitude(Vec3<Length>{p.x, p.y, 0.0 * mm});
    };

    for (SuitType suit : k_suits) {
        Length const clearance =
            suitRadiusMm(suit) + k_arm_segment_radius_mm * suitOffsetScale(suit);
        for (Vec3<double> const& aim : horizontal_aims) {
            std::vector<PlayerState> states;
            for (double frac : fractions) {
                PlayerState idle;
                idle.suit_type = suit;
                states.push_back(idle);

                PlayerState windup;
                windup.suit_type = suit;
                windup.arm_charge_ns =
                    std::max<NanosecondI64>(scaled_nanos(k_arm_spinup_ns, frac), 1 * ns);
                states.push_back(windup);

                PlayerState throw_state;
                throw_state.suit_type = suit;
                throw_state.arm_cooldown_remaining = k_reload - scaled_nanos(swing, frac);
                states.push_back(throw_state);

                PlayerState return_state;
                return_state.suit_type = suit;
                return_state.arm_cooldown_remaining = k_reload - swing - scaled_nanos(ret, frac);
                states.push_back(return_state);
            }

            for (PlayerState const& state : states) {
                ArmPose const pose = armPose(state, aim);
                ArmMotion const motion = armMotion(state);
                for (int i = 0; i <= 10; ++i) {
                    double const t = static_cast<double>(i) / 10.0;
                    Vec3<Length> const on_first = pose.root + (pose.elbow - pose.root) * t;
                    Vec3<Length> const on_second = pose.elbow + (pose.hand - pose.elbow) * t;
                    EXPECT_GE(axis_distance(on_first), clearance)
                        << static_cast<int>(suit) << " aim=(" << aim.x << "," << aim.y
                        << ") phase=" << static_cast<int>(motion.phase) << " t=" << t;
                    EXPECT_GE(axis_distance(on_second), clearance)
                        << static_cast<int>(suit) << " aim=(" << aim.x << "," << aim.y
                        << ") phase=" << static_cast<int>(motion.phase) << " t=" << t;
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
