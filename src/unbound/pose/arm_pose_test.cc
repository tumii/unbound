#include "src/unbound/pose/arm_pose.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/pose/arm_chain.hpp"
#include "src/unbound/pose/arm_rig.hpp"
#include "src/unbound/pose/weapon_parts.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// armMotion/armPose/armWeaponBoxPose's own \detail (PLAN-utility-arm-rig: the keyframe rig). The
// arm's real reload (weapon::describe(an arm throwable).cooldown) and the swing/return durations
// are read symbolically throughout -- never assumed to be any particular millisecond figure -- so
// these tests hold regardless of how those tuning numbers are retuned.
namespace unbound {
namespace {

// The tick every pose below is evaluated at.
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);

// An aim along `dir` from `state`'s eye: `frame == dir` exactly, the target 1 km out along it (the
// aim of an agent without an aim point).
WeaponAim along(PlayerState const& state, Vec3<double> const& dir) {
    return WeaponAim{dir, eyePoint(state) + dir * k_view_aim_distance_mm};
}

// The swap animation's length in ticks for `suit`: its `slot_switch_duration` over one tick.
int switchTicks(suit::SuitType suit) {
    return static_cast<int>(toNanos(suit::describe(suit).slot_switch_duration) / k_physics_tick_ns);
}

// A swap stamp that leaves `ticks_left` ticks of `suit`'s swap animation at `k_now` (0 = finished).
std::optional<TickPoint> switchStampWithTicksLeft(suit::SuitType suit, int ticks_left) {
    return k_now -
           static_cast<std::int64_t>(switchTicks(suit) - ticks_left) * k_physics_tick_ns * ns;
}

using namespace mp_units::si::unit_symbols;

inline constexpr Length k_tol = 1e-6 * mm;

NanosecondI64 const k_reload = weapon::describe(weapon::k_default_arm_throw).cooldown;

std::array<suit::SuitType, 3> const k_suits = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                               suit::SuitType::k_heavy};
std::array<Vec3<double>, 4> const k_cardinal_aims = {
    Vec3<double>{1.0, 0.0, 0.0},
    Vec3<double>{-1.0, 0.0, 0.0},
    Vec3<double>{0.0, 1.0, 0.0},
    Vec3<double>{0.0, -1.0, 0.0},
};

// --- armMotion ---

TEST(ArmMotionTest, AllZeroStateIsIdleAtZeroProgress) {
    PlayerState state;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_idle);
    EXPECT_DOUBLE_EQ(motion.progress, 0.0);
}

TEST(ArmMotionTest, ChargeBelowSpinupGivesWindupProportionalProgress) {
    PlayerState state;
    state.arm.charge_ns = toNanos(k_arm_spinup_ns) / 2 * ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_windup);
    EXPECT_NEAR(motion.progress, 0.5, 1e-9);
}

TEST(ArmMotionTest, ChargeAtOrPastSpinupClampsProgressToOne) {
    PlayerState at_spinup;
    at_spinup.arm.charge_ns = k_arm_spinup_ns;
    EXPECT_EQ(armMotion(at_spinup).phase, ArmPhase::k_windup);
    EXPECT_NEAR(armMotion(at_spinup).progress, 1.0, 1e-9);

    PlayerState past_spinup;
    past_spinup.arm.charge_ns = toNanos(k_arm_spinup_ns) * 2 * ns;
    EXPECT_EQ(armMotion(past_spinup).phase, ArmPhase::k_windup);
    EXPECT_NEAR(armMotion(past_spinup).progress, 1.0, 1e-9);
}

TEST(ArmMotionTest, CooldownAtReloadIsThrowAtZeroProgress) {
    PlayerState state;
    state.arm.cooldown_remaining = k_reload;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_throw);
    EXPECT_NEAR(motion.progress, 0.0, 1e-9);
}

TEST(ArmMotionTest, CooldownPastHalfTheSwingIsThrowAtHalfProgress) {
    PlayerState state;
    state.arm.cooldown_remaining = k_reload - toNanos(k_arm_throw_swing_ns) / 2 * ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_throw);
    EXPECT_NEAR(motion.progress, 0.5, 1e-9);
}

TEST(ArmMotionTest, CooldownAtTheSwingBoundaryIsReturnAtZeroProgress) {
    PlayerState state;
    state.arm.cooldown_remaining = k_reload - k_arm_throw_swing_ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_return);
    EXPECT_NEAR(motion.progress, 0.0, 1e-9);
}

TEST(ArmMotionTest, CooldownMidReturnIsReturnAtHalfProgress) {
    PlayerState state;
    state.arm.cooldown_remaining =
        k_reload - k_arm_throw_swing_ns - toNanos(k_arm_throw_return_ns) / 2 * ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_return);
    EXPECT_NEAR(motion.progress, 0.5, 1e-9);
}

TEST(ArmMotionTest, ZeroCooldownWithNoChargeIsIdle) {
    PlayerState state;
    state.arm.cooldown_remaining = 0 * ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_idle);
    EXPECT_DOUBLE_EQ(motion.progress, 0.0);
}

// PLAN-arm-alternatives: armMotion's own \brief -- the reload armMotion reads off a positive
// arm.cooldown_remaining is armFireCooldownNs(state.arm.item), not always weapon::describe(an arm
// throwable) .fire_cooldown -- the grapple's own 1.5s cycle
// (weapon::describe(weapon::WeaponType::k_grapple).cooldown), distinct from the grenade/protector
// throw cooldown every other ArmMotionTest above measures against.
TEST(ArmMotionTest, GrappleCooldownReadsTheGrapplesOwnFireCooldownNotTheArmThrowsReload) {
    ASSERT_NE(weapon::describe(weapon::WeaponType::k_grapple).cooldown, k_reload)
        << "test setup: the grapple's own cooldown must differ from the arm throw's for this to "
           "distinguish the two";

    PlayerState at_full;
    at_full.arm.item = ArmItem::k_grapple;
    at_full.arm.cooldown_remaining = weapon::describe(weapon::WeaponType::k_grapple).cooldown;
    ArmMotion const at_full_motion = armMotion(at_full);
    EXPECT_EQ(at_full_motion.phase, ArmPhase::k_throw);
    EXPECT_NEAR(at_full_motion.progress, 0.0, 1e-9);

    PlayerState past_swing;
    past_swing.arm.item = ArmItem::k_grapple;
    past_swing.arm.cooldown_remaining =
        weapon::describe(weapon::WeaponType::k_grapple).cooldown - k_arm_throw_swing_ns;
    ArmMotion const past_swing_motion = armMotion(past_swing);
    EXPECT_EQ(past_swing_motion.phase, ArmPhase::k_return);
    EXPECT_NEAR(past_swing_motion.progress, 0.0, 1e-9);
}

// "charge wins if a cooldown is also positive."
TEST(ArmMotionTest, APositiveChargeWinsOverAPositiveCooldown) {
    PlayerState state;
    state.arm.charge_ns = toNanos(k_arm_spinup_ns) / 50 * ns;  // 2% of spinup
    state.arm.cooldown_remaining = k_reload;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_windup);
    EXPECT_NEAR(motion.progress, 0.02, 1e-9);
}

// --- armWeaponBoxPose (PLAN-weapon-presentation) ---

PlayerState makeArmWeaponState(suit::SuitType suit, weapon::WeaponType arm_weapon) {
    PlayerState state;
    state.suit_type = suit;
    state.arm.item = ArmItem::k_weapon;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = arm_weapon;
    return state;
}

// At full held the box is exactly the arm slot's firing-aligned pose (heldWeaponPose with the arm
// slot current): placed by the firing point, not by the hand.
TEST(ArmWeaponBoxPoseTest, AtFullHeldTheBoxIsExactlyTheHeldWeaponPose) {
    PlayerState state = makeArmWeaponState(suit::SuitType::k_medium, weapon::WeaponType::k_railgun);
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    state.slots.switched_at = switchStampWithTicksLeft(state.suit_type, 0);
    Vec3<double> const aim_dir = normalized(Vec3<double>{1.0, 0.2, -0.1});

    WeaponBoxPose const pose = armWeaponBoxPose(state, along(state, aim_dir), k_now);
    WeaponBoxPose const held = heldWeaponPose(state, along(state, aim_dir));

    EXPECT_NEAR(pose.forward.x, held.forward.x, 1e-9);
    EXPECT_NEAR(pose.forward.y, held.forward.y, 1e-9);
    EXPECT_NEAR(pose.forward.z, held.forward.z, 1e-9);
    EXPECT_NEAR(pose.right.x, held.right.x, 1e-9);
    EXPECT_NEAR(pose.right.y, held.right.y, 1e-9);
    EXPECT_NEAR(pose.right.z, held.right.z, 1e-9);

    EXPECT_QUANTITY_NEAR(held.center.x, pose.center.x, k_tol);
    EXPECT_QUANTITY_NEAR(held.center.y, pose.center.y, k_tol);
    EXPECT_QUANTITY_NEAR(held.center.z, pose.center.z, k_tol);
}

// While the arm slot is neither current nor the just-left previous slot the box is the hanging
// weapon (hangingWeaponPose on side +1) and the two-segment arm's effector is on the rear end of
// its bottom face, for every suit and a pitch sweep.
TEST(ArmWeaponBoxPoseTest, WhenUnselectedTheBoxHangsAndTheArmGripsItsRearEnd) {
    for (suit::SuitType suit : k_suits) {
        for (double pitch_deg : {-45.0, 0.0, 45.0}) {
            PlayerState state = makeArmWeaponState(suit, weapon::WeaponType::k_railgun);
            state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
            state.slots.previous = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
            state.slots.switched_at = switchStampWithTicksLeft(state.suit_type, 0);
            Vec3<double> const aim_dir =
                aimDirFromYawPitch(0.0, pitch_deg * std::numbers::pi_v<double> / 180.0);

            WeaponBoxPose const box = armWeaponBoxPose(state, along(state, aim_dir), k_now);
            WeaponBoxPose const hanging = hangingWeaponPose(
                state, aim_dir, 1.0,
                weaponFrameVec(weaponBoxHalfExtents(weapon::WeaponType::k_railgun)));
            EXPECT_QUANTITY_NEAR(hanging.center.x, box.center.x, k_tol);
            EXPECT_QUANTITY_NEAR(hanging.center.y, box.center.y, k_tol);
            EXPECT_QUANTITY_NEAR(hanging.center.z, box.center.z, k_tol);
            EXPECT_NEAR(dot(hanging.forward, box.forward), 1.0, 1e-12);

            ArmPose const arm = armPose(state, along(state, aim_dir), k_now, {});
            ASSERT_EQ(arm.segment_count, 2);
            Vec3<Length> const grip = armGripPoint(box, -box.half_extents.z);
            EXPECT_QUANTITY_NEAR(grip.x, arm.joint[2].x, k_tol) << static_cast<int>(suit);
            EXPECT_QUANTITY_NEAR(grip.y, arm.joint[2].y, k_tol);
            EXPECT_QUANTITY_NEAR(grip.z, arm.joint[2].z, k_tol);
        }
    }
}

// Mid-switch: the forward direction's angle to the held orientation decreases monotonically as
// slotSwitchProgress increases from 0 to 1 -- "forward between the two (angle monotone in
// progress)".
TEST(ArmWeaponBoxPoseTest, MidSwitchForwardAngleToHeldDecreasesMonotonicallyWithProgress) {
    PlayerState state = makeArmWeaponState(suit::SuitType::k_medium, weapon::WeaponType::k_railgun);
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};
    WeaponBoxPose const held = heldWeaponPose(state, along(state, aim_dir));

    double previous_angle_to_held = -1.0;
    int const total = switchTicks(state.suit_type);
    for (int ticks : {total, total * 3 / 4, total / 2, total / 4, 0}) {
        state.slots.switched_at = switchStampWithTicksLeft(state.suit_type, ticks);
        WeaponBoxPose const pose = armWeaponBoxPose(state, along(state, aim_dir), k_now);
        double const cos_angle = std::clamp(dot(pose.forward, held.forward), -1.0, 1.0);
        double const angle_to_held = std::acos(cos_angle);
        if (previous_angle_to_held >= 0.0) {
            EXPECT_LE(angle_to_held, previous_angle_to_held + 1e-9) << "ticks=" << ticks;
        }
        previous_angle_to_held = angle_to_held;
    }
    EXPECT_NEAR(previous_angle_to_held, 0.0, 1e-6) << "fully held must face exactly held.forward";
}

// Blend endpoint: at slotSwitchProgress == 0 (the tick the arm slot just became current) the box
// is the hanging box and the arm still grips its rear end.
TEST(ArmWeaponBoxPoseTest, AtSwitchProgressZeroTheBoxHangsAndTheArmGripsItsRearEnd) {
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    PlayerState becoming_current =
        makeArmWeaponState(suit::SuitType::k_medium, weapon::WeaponType::k_railgun);
    becoming_current.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    becoming_current.slots.switched_at = switchStampWithTicksLeft(
        becoming_current.suit_type, switchTicks(becoming_current.suit_type));
    ASSERT_NEAR(slotSwitchProgress(becoming_current, k_now), 0.0, 1e-9);

    PlayerState never_selected =
        makeArmWeaponState(suit::SuitType::k_medium, weapon::WeaponType::k_railgun);
    never_selected.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    never_selected.slots.previous = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    never_selected.slots.switched_at = switchStampWithTicksLeft(never_selected.suit_type, 0);

    WeaponBoxPose const at_zero =
        armWeaponBoxPose(becoming_current, along(becoming_current, aim_dir), k_now);
    WeaponBoxPose const idle =
        armWeaponBoxPose(never_selected, along(never_selected, aim_dir), k_now);

    EXPECT_NEAR(at_zero.forward.x, idle.forward.x, 1e-9);
    EXPECT_NEAR(at_zero.forward.y, idle.forward.y, 1e-9);
    EXPECT_NEAR(at_zero.forward.z, idle.forward.z, 1e-9);
    EXPECT_NEAR(at_zero.right.x, idle.right.x, 1e-9);
    EXPECT_NEAR(at_zero.right.y, idle.right.y, 1e-9);
    EXPECT_NEAR(at_zero.right.z, idle.right.z, 1e-9);

    Vec3<Length> const grip = armGripPoint(at_zero, -at_zero.half_extents.z);
    Vec3<Length> const hand =
        armPose(becoming_current, along(becoming_current, aim_dir), k_now, {}).joint[2];
    EXPECT_QUANTITY_NEAR(grip.x, hand.x, k_tol);
    EXPECT_QUANTITY_NEAR(grip.y, hand.y, k_tol);
    EXPECT_QUANTITY_NEAR(grip.z, hand.z, k_tol);
}

// --- armPose ---

Vec3<double> const k_world_up{0.0, 0.0, 1.0};

// armPose's root: `bodyPoint(state, heading, suitGeometry(suit).arm.root)` (feet at the origin
// for every default-constructed test state).
Vec3<Length> expectedRoot(suit::SuitType suit, Vec3<double> const& aim_dir) {
    PlayerState state;
    state.suit_type = suit;
    return detail::bodyPoint(state, detail::headingBasis(aim_dir), suitGeometry(suit).arm.root);
}

// The root is the modelling arm root placed in the body frame, and sits behind the body (the
// ArmGeometry invariant `arm.root.forward < 0`).
TEST(ArmPoseTest, RootIsTheModellingArmRootInTheBodyFrameBehindTheBody) {
    for (suit::SuitType suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState state;
            state.suit_type = suit;
            ArmPose const pose = armPose(state, along(state, aim), k_now, {});
            Vec3<Length> const expected = expectedRoot(suit, aim);
            EXPECT_QUANTITY_NEAR(expected.x, pose.joint[0].x, k_tol) << static_cast<int>(suit);
            EXPECT_QUANTITY_NEAR(expected.y, pose.joint[0].y, k_tol) << static_cast<int>(suit);
            EXPECT_QUANTITY_NEAR(expected.z, pose.joint[0].z, k_tol) << static_cast<int>(suit);
            detail::HeadingBasis const heading = detail::headingBasis(aim);
            EXPECT_LT(dot(pose.joint[0], heading.horizontal), 0.0 * mm) << static_cast<int>(suit);
        }
    }
}

// The plain idle (grenade, no flags) is the `k_idle` keyframe by forward kinematics from the root.
TEST(ArmPoseTest, IdlePoseIsTheIdleKeyframe) {
    for (suit::SuitType suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState state;
            state.suit_type = suit;
            ArmPose const pose = armPose(state, along(state, aim), k_now, {});
            ASSERT_EQ(pose.segment_count, 3);
            std::array<Length, 3> const lengths = detail::armSegmentLengths(suit);
            std::array<Vec3<Length>, 4> const expected =
                armForward(expectedRoot(suit, aim), aim,
                           armKeyframeDirections(ArmKeyframe::k_idle, suit, 1.0), lengths, 3);
            for (std::size_t i = 0; i < 4; ++i) {
                EXPECT_QUANTITY_NEAR(expected[i].x, pose.joint[i].x, 1e-9 * mm)
                    << static_cast<int>(suit) << " joint " << i;
                EXPECT_QUANTITY_NEAR(expected[i].y, pose.joint[i].y, 1e-9 * mm);
                EXPECT_QUANTITY_NEAR(expected[i].z, pose.joint[i].z, 1e-9 * mm);
            }
        }
    }
}

// At the start of the throw swing (k_throw, progress 0) the hand is on throwOrigin, the point the
// sim spawns the grenade at, for every suit and the four horizontal cardinal aims.
TEST(ArmPoseTest, HandAtTheStartOfTheSwingIsOnThrowOrigin) {
    for (suit::SuitType suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState state;
            state.suit_type = suit;
            state.arm.cooldown_remaining = k_reload;
            ASSERT_EQ(armMotion(state).phase, ArmPhase::k_throw);
            ASSERT_NEAR(armMotion(state).progress, 0.0, 1e-9);

            ArmPose const pose = armPose(state, along(state, aim), k_now, {});
            Vec3<Length> const target = throwOrigin(state, aim);
            EXPECT_QUANTITY_NEAR(target.x, pose.joint[3].x, k_tol)
                << static_cast<int>(suit) << " aim=(" << aim.x << "," << aim.y << ")";
            EXPECT_QUANTITY_NEAR(target.y, pose.joint[3].y, k_tol);
            EXPECT_QUANTITY_NEAR(target.z, pose.joint[3].z, k_tol);
        }
    }
}

// Every segment keeps its own exact length (relative 1e-9) for every suit, phase and progress.
TEST(ArmPoseTest, EverySegmentHoldsItsExactLengthInEveryPhase) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    std::array<double, 5> const fractions = {0.0, 0.25, 0.5, 0.75, 1.0};
    NanosecondI64 const swing = k_arm_throw_swing_ns;
    NanosecondI64 const ret = k_arm_throw_return_ns;

    auto const scaled_nanos = [](NanosecondI64 total, double fraction) {
        return static_cast<std::int64_t>(std::llround(toNanos(total) * fraction)) * ns;
    };

    for (suit::SuitType suit : k_suits) {
        std::array<Length, 3> const lengths = detail::armSegmentLengths(suit);
        std::vector<PlayerState> states;
        for (double frac : fractions) {
            PlayerState idle;
            idle.suit_type = suit;
            states.push_back(idle);

            PlayerState windup;
            windup.suit_type = suit;
            windup.arm.charge_ns =
                std::max<NanosecondI64>(scaled_nanos(k_arm_spinup_ns, frac), 1 * ns);
            states.push_back(windup);

            PlayerState throw_state;
            throw_state.suit_type = suit;
            throw_state.arm.cooldown_remaining = k_reload - scaled_nanos(swing, frac);
            states.push_back(throw_state);

            PlayerState return_state;
            return_state.suit_type = suit;
            return_state.arm.cooldown_remaining = k_reload - swing - scaled_nanos(ret, frac);
            states.push_back(return_state);
        }

        for (PlayerState const& state : states) {
            ArmPose const pose = armPose(state, along(state, aim), k_now, {});
            ASSERT_EQ(pose.segment_count, 3);
            for (std::size_t i = 0; i < 3; ++i) {
                EXPECT_QUANTITY_NEAR(lengths[i], magnitude(pose.joint[i + 1] - pose.joint[i]),
                                     lengths[i] * 1e-9)
                    << static_cast<int>(suit)
                    << " phase=" << static_cast<int>(armMotion(state).phase) << " segment " << i;
            }
        }
    }
}

TEST(ArmPoseTest, PoseIsFiniteForAVerticalAim) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_medium;
    Vec3<double> const aim{0.0, 0.0, 1.0};
    ArmPose const pose = armPose(state, along(state, aim), k_now, {});
    for (Vec3<Length> const& joint : pose.joint) {
        EXPECT_TRUE(std::isfinite(joint.x.numerical_value_in(mm)));
        EXPECT_TRUE(std::isfinite(joint.y.numerical_value_in(mm)));
        EXPECT_TRUE(std::isfinite(joint.z.numerical_value_in(mm)));
    }
}

TEST(ArmPoseTest, SegmentRadiusIsTheModellingArmSegmentRadius) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (suit::SuitType suit : k_suits) {
        PlayerState state;
        state.suit_type = suit;
        ArmPose const pose = armPose(state, along(state, aim), k_now, {});
        EXPECT_QUANTITY_NEAR(MilliMeterF64{suitGeometry(suit).arm.segment_radius},
                             pose.segment_radius, k_tol);
    }
}

// PLAN-utility-arm-rig criterion 5: for grenade, protector and flag arms (flags empty), every point
// along all three segments stays outside every body part except the backpack (the arm's own
// mount) -- spheres, capsules, cylinders taken as capsules, and boxes -- each grown by
// `segment_radius`, for every suit, phase and progress at the four horizontal cardinal aims. A
// relation off the suit's own body data, never a pinned distance.
TEST(ArmPoseTest, EverySegmentPointStaysOutsideTheBodyForEveryThrowItemPhaseAndCardinalAim) {
    std::array<double, 5> const fractions = {0.0, 0.25, 0.5, 0.75, 1.0};
    NanosecondI64 const swing = k_arm_throw_swing_ns;
    NanosecondI64 const ret = k_arm_throw_return_ns;

    auto const scaled_nanos = [](NanosecondI64 total, double fraction) {
        return static_cast<std::int64_t>(std::llround(toNanos(total) * fraction)) * ns;
    };

    for (suit::SuitType suit : k_suits) {
        double const grow_mm =
            static_cast<double>(suitGeometry(suit).arm.segment_radius.numerical_value_in(mm));
        std::span<BodyPart const> const body = suitBody(suit);
        auto const as_mm = [](FrameOffsetMm o) {
            return Vec3<double>{static_cast<double>(o.right.numerical_value_in(mm)),
                                static_cast<double>(o.forward.numerical_value_in(mm)),
                                static_cast<double>(o.up.numerical_value_in(mm))};
        };
        auto const clipped_part = [&](Vec3<double> const& q) -> std::optional<BodyPartKind> {
            for (BodyPart const& part : body) {
                if (part.kind == BodyPartKind::k_backpack) continue;
                Vec3<double> const a = as_mm(part.a);
                double const reach =
                    static_cast<double>(part.radius.numerical_value_in(mm)) + grow_mm;
                switch (part.shape) {
                    case BodyPartShape::k_sphere:
                        if (magnitude(q - a) < reach) return part.kind;
                        break;
                    case BodyPartShape::k_capsule:
                    case BodyPartShape::k_cylinder: {
                        Vec3<double> const ab = as_mm(part.b) - a;
                        double const s = std::clamp(dot(q - a, ab) / dot(ab, ab), 0.0, 1.0);
                        if (magnitude(q - (a + ab * s)) < reach) return part.kind;
                        break;
                    }
                    case BodyPartShape::k_box: {
                        Vec3<double> const h = as_mm(part.half_extents);
                        if (std::abs(q.x - a.x) < h.x + grow_mm &&
                            std::abs(q.y - a.y) < h.y + grow_mm &&
                            std::abs(q.z - a.z) < h.z + grow_mm) {
                            return part.kind;
                        }
                        break;
                    }
                }
            }
            return std::nullopt;
        };
        for (Vec3<double> const& aim : k_cardinal_aims) {
            detail::HeadingBasis const heading = detail::headingBasis(aim);
            std::vector<PlayerState> states;
            for (double frac : fractions) {
                PlayerState idle;
                idle.suit_type = suit;
                states.push_back(idle);

                PlayerState windup;
                windup.suit_type = suit;
                windup.arm.charge_ns =
                    std::max<NanosecondI64>(scaled_nanos(k_arm_spinup_ns, frac), 1 * ns);
                states.push_back(windup);

                PlayerState throw_state;
                throw_state.suit_type = suit;
                throw_state.arm.cooldown_remaining = k_reload - scaled_nanos(swing, frac);
                states.push_back(throw_state);

                PlayerState return_state;
                return_state.suit_type = suit;
                return_state.arm.cooldown_remaining = k_reload - swing - scaled_nanos(ret, frac);
                states.push_back(return_state);
            }

            for (ArmItem const item :
                 {ArmItem::k_grenade, ArmItem::k_protector_turret, ArmItem::k_flag}) {
                for (PlayerState state : states) {
                    state.arm.item = item;
                    ArmPose const pose = armPose(state, along(state, aim), k_now, {});
                    ArmMotion const motion = armMotion(state);
                    for (std::size_t segment = 0; segment < pose.segment_count; ++segment) {
                        Vec3<Length> const start = pose.joint[segment];
                        Vec3<Length> const end = pose.joint[segment + 1];
                        for (int i = 0; i <= 10; ++i) {
                            double const t = static_cast<double>(i) / 10.0;
                            Vec3<Length> const on_segment = start + (end - start) * t;
                            Vec3<double> const p{on_segment.x.numerical_value_in(mm),
                                                 on_segment.y.numerical_value_in(mm),
                                                 on_segment.z.numerical_value_in(mm)};
                            std::optional<BodyPartKind> const clipped = clipped_part(Vec3<double>{
                                dot(p, heading.right), dot(p, heading.horizontal), p.z});
                            EXPECT_FALSE(clipped.has_value())
                                << "part=" << (clipped ? static_cast<int>(*clipped) : -1)
                                << " suit=" << static_cast<int>(suit) << " aim=(" << aim.x << ","
                                << aim.y << ") phase=" << static_cast<int>(motion.phase)
                                << " t=" << t << " item=" << static_cast<int>(item);
                        }
                    }
                }
            }
        }
    }
}

// Smoke: the throw as a whole story, through the same phase transitions the sim drives armMotion
// with -- a full windup lifts the hand out of the idle pose, the swing starts with the hand on
// throwOrigin above the root, and the follow-through ends lower than it started.
TEST(ArmPoseTest, FullWindupThenThrowLeavesTheIdlePoseAndSwingsDownFromThrowOrigin) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    suit::SuitType const suit = suit::SuitType::k_light;

    PlayerState idle_state;
    idle_state.suit_type = suit;
    ArmPose const idle_pose = armPose(idle_state, along(idle_state, aim), k_now, {});

    PlayerState full_windup;
    full_windup.suit_type = suit;
    full_windup.arm.charge_ns = k_arm_spinup_ns;
    ASSERT_EQ(armMotion(full_windup).phase, ArmPhase::k_windup);
    ASSERT_NEAR(armMotion(full_windup).progress, 1.0, 1e-9);
    ArmPose const windup_pose = armPose(full_windup, along(full_windup, aim), k_now, {});
    EXPECT_GT(magnitude(windup_pose.joint[3] - idle_pose.joint[3]), 50.0 * mm)
        << "the hand must have left the idle pose by the top of the windup";

    PlayerState release_state;
    release_state.suit_type = suit;
    release_state.arm.cooldown_remaining = k_reload;
    ArmPose const release_pose = armPose(release_state, along(release_state, aim), k_now, {});
    EXPECT_GT(release_pose.joint[3].z, release_pose.joint[0].z);

    PlayerState end_of_swing;
    end_of_swing.suit_type = suit;
    end_of_swing.arm.cooldown_remaining = k_reload - k_arm_throw_swing_ns;
    ASSERT_EQ(armMotion(end_of_swing).phase, ArmPhase::k_return);
    ASSERT_NEAR(armMotion(end_of_swing).progress, 0.0, 1e-9);
    ArmPose const follow_pose = armPose(end_of_swing, along(end_of_swing, aim), k_now, {});
    EXPECT_LT(follow_pose.joint[3].z, release_pose.joint[3].z);
}

// --- PLAN-modelling-firing-positions: the arm reaches launchers placed by the firing point ---

std::array<Vec3<double>, 3> const k_launcher_aims = {
    Vec3<double>{1.0, 0.0, 0.0},
    normalized(Vec3<double>{0.3, -0.8, 0.4}),
    normalized(Vec3<double>{-0.6, 0.2, -0.5}),
};

void expectNearPoint(Vec3<Length> const& expected, Vec3<Length> const& actual) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, k_tol);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, k_tol);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, k_tol);
}

// A held arm-slot weapon: its muzzle end plus the rotated muzzle anchor is the right-shoulder
// firing point, for every suit.
TEST(ArmWeaponBoxPoseTest, HeldArmWeaponsMuzzleIsTheRightShoulderFiringPointForEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeArmWeaponState(suit, weapon::WeaponType::k_railgun);
        state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        state.slots.switched_at = switchStampWithTicksLeft(suit, 0);
        FrameOffsetMm const m = weaponMuzzleAnchor(weapon::WeaponType::k_railgun);
        for (Vec3<double> const& aim : k_launcher_aims) {
            WeaponBoxPose const box = armWeaponBoxPose(state, along(state, aim), k_now);
            Vec3<Length> const muzzle =
                box.center + box.forward * box.half_extents.z + box.right * MilliMeterF64{m.right} +
                box.up * MilliMeterF64{m.up} + box.forward * MilliMeterF64{m.forward};
            expectNearPoint(firingPoint(state, aim, FiringMount::k_right_shoulder), muzzle);
        }
    }
}

// Held and settled, the arm weapon's box is exactly firingWeaponPose(k_arm) for the caller's aim,
// an aim point off the view ray included.
TEST(ArmWeaponBoxPoseTest, HeldArmWeaponIsTheArmFiringPoseForAnOffRayAimPoint) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeArmWeaponState(suit, weapon::WeaponType::k_railgun);
        state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        state.slots.switched_at = switchStampWithTicksLeft(suit, 0);
        Vec3<double> const view{1.0, 0.0, 0.0};
        WeaponAim const aim = weaponAim(
            state, eyePoint(state) + Vec3<Length>{2500.0 * mm, -1200.0 * mm, 900.0 * mm}, view);
        WeaponBoxPose const box = armWeaponBoxPose(state, aim, k_now);
        WeaponBoxPose const firing = firingWeaponPose(state, aim, InventorySlot::k_arm);
        expectNearPoint(firing.center, box.center);
        EXPECT_NEAR(dot(firing.forward, box.forward), 1.0, 1e-9);
        EXPECT_NEAR(dot(firing.right, box.right), 1.0, 1e-9);
    }
}

// The grapple launcher points from its muzzle at an off-ray aim point (roundDirection), its
// muzzle end still on grappleMuzzlePoint at the aim frame.
TEST(ArmWeaponBoxPoseTest, GrappleLauncherPointsAtAnOffRayAimPointFromItsMuzzle) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state;
        state.suit_type = suit;
        state.arm.item = ArmItem::k_grapple;
        Vec3<double> const view{1.0, 0.0, 0.0};
        WeaponAim const aim = weaponAim(
            state, eyePoint(state) + Vec3<Length>{4000.0 * mm, 2000.0 * mm, 1000.0 * mm}, view);
        WeaponBoxPose const box = armWeaponBoxPose(state, aim, k_now);
        Vec3<Length> const muzzle = grappleMuzzlePoint(state, aim.frame);
        expectNearPoint(muzzle, box.center + box.forward * box.half_extents.z);
        EXPECT_NEAR(dot(box.forward, roundDirection(muzzle, aim)), 1.0, 1e-12);
        EXPECT_NEAR(dot(box.forward, normalized(aim.target - muzzle)), 1.0, 1e-12);
    }
}

TEST(ArmWeaponBoxPoseTest, GrappleLaunchersMuzzleEndIsTheRightShoulderFiringPointForEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state;
        state.suit_type = suit;
        state.arm.item = ArmItem::k_grapple;
        for (Vec3<double> const& aim : k_launcher_aims) {
            WeaponAim const launcher_aim = along(state, aim);
            WeaponBoxPose const box = armWeaponBoxPose(state, launcher_aim, k_now);
            Vec3<double> const forward = roundDirection(
                firingPoint(state, aim, FiringMount::k_right_shoulder), launcher_aim);
            EXPECT_NEAR(dot(box.forward, forward), 1.0, 1e-12);
            expectNearPoint(firingPoint(state, aim, FiringMount::k_right_shoulder),
                            box.center + box.forward * box.half_extents.z);
        }
    }
}

// The launcher-holding items pose the two-segment weapon arm: the utility arm's first two
// segments, exact lengths, the modelling radius.
TEST(ArmPoseTest, LauncherHoldingArmIsTwoSegmentsOfTheModellingLengthsAndRadius) {
    for (suit::SuitType const suit : k_suits) {
        std::array<Length, 3> const lengths = detail::armSegmentLengths(suit);
        PlayerState held = makeArmWeaponState(suit, weapon::WeaponType::k_railgun);
        held.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        held.slots.switched_at = switchStampWithTicksLeft(suit, 0);
        PlayerState grapple;
        grapple.suit_type = suit;
        grapple.arm.item = ArmItem::k_grapple;
        for (PlayerState const& state : {held, grapple}) {
            for (Vec3<double> const& aim : k_launcher_aims) {
                ArmPose const pose = armPose(state, along(state, aim), k_now, {});
                ASSERT_EQ(pose.segment_count, 2);
                EXPECT_QUANTITY_NEAR(lengths[0], magnitude(pose.joint[1] - pose.joint[0]),
                                     lengths[0] * 1e-9);
                EXPECT_QUANTITY_NEAR(lengths[1], magnitude(pose.joint[2] - pose.joint[1]),
                                     lengths[1] * 1e-9);
                EXPECT_QUANTITY_NEAR(MilliMeterF64{suitGeometry(suit).arm.segment_radius},
                                     pose.segment_radius, k_tol);
            }
        }
    }
}

}  // namespace
}  // namespace unbound
