/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/forearm_mount.hpp"
#include "src/unbound/animation/hand_carry.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/animation/weapon_blend.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/modelling/suit/forearm_hull.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The melee grip on the left forearm armour from the headers' Doxygen: meleeArcProgress,
// meleeStowProgress, the put-back shares, meleeSlotBox through rest, grab, arc and put-back, and
// humanArmPoses' melee rules (criteria 7-11). The grab's and the put-back's lengths are used only
// through `k_melee_grab_end` and `k_melee_stow_duration`; no eased value between the bounds is
// pinned.
namespace unbound {
namespace {

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr MilliMeterF64 k_tol = 1e-6 * mm;
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<weapon::WeaponType, 2> k_melee_weapons = {weapon::WeaponType::k_sword,
                                                               weapon::WeaponType::k_shock_baton};
constexpr std::array<double, 5> k_pitches_deg = {-89.0, -45.0, 0.0, 45.0, 89.0};

Vec3<double> aimAt(double yaw_deg, double pitch_deg) {
    return aimDirFromYawPitch(yaw_deg * std::numbers::pi / 180.0,
                              pitch_deg * std::numbers::pi / 180.0);
}

WeaponAim along(PlayerState const& state, Vec3<double> const& dir) {
    return WeaponAim{dir, eyePoint(state) + dir * k_view_aim_distance_mm};
}

weapon::WeaponType firstOfCategory(weapon::WeaponCategoryType category) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (weapon::category(type) == category) return type;
    }
    return weapon::WeaponType::k_none;
}

// `suit` with melee weapon `melee`, then a side arm, a small, a medium and a large gun in
// positions 1..4 (each only if the suit carries that class), settled on `current`.
PlayerState meleeState(suit::SuitType suit, weapon::WeaponType melee, InventorySlot current) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    suit::WeaponCapacity const& capacity = suit::describe(suit).capacity;
    auto const put = [&](InventorySlot slot, weapon::WeaponCategoryType c, int count) {
        state.spawn.loadout.weapons[static_cast<std::size_t>(slot)] =
            count > 0 ? firstOfCategory(c) : weapon::WeaponType::k_none;
    };
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = melee;
    put(InventorySlot::k_weapon_1, weapon::WeaponCategoryType::k_side_arm, capacity.sidearm);
    put(InventorySlot::k_weapon_2, weapon::WeaponCategoryType::k_small, capacity.small);
    put(InventorySlot::k_weapon_3, weapon::WeaponCategoryType::k_medium, capacity.medium);
    put(InventorySlot::k_weapon_4, weapon::WeaponCategoryType::k_large, capacity.large);
    state.live.slots.current = static_cast<std::uint8_t>(current);
    state.live.melee.swing_yaw = yawToQuantum(0.4);
    state.live.melee.swing_pitch = pitchToQuantum(0.1);
    return state;
}

weapon::WeaponType meleeOfState(PlayerState const& state) {
    return state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
}

// `state` `elapsed` into its melee weapon's cooldown.
PlayerState atElapsed(PlayerState state, std::int64_t elapsed_ns) {
    state.live.melee.cooldown_remaining = meleeCooldown(meleeOfState(state)) - elapsed_ns * ns;
    return state;
}

// `state` at swing progress `q` (rounded to the nanosecond).
PlayerState atSwing(PlayerState const& state, double q) {
    return atElapsed(
        state, std::llround(static_cast<double>(toNanos(meleeOf(meleeOfState(state)).swing)) * q));
}

// `state` at put-back progress `p` (rounded to the nanosecond).
PlayerState atStow(PlayerState const& state, double p) {
    return atElapsed(state,
                     toNanos(meleeOf(meleeOfState(state)).swing) +
                         std::llround(static_cast<double>(toNanos(k_melee_stow_duration)) * p));
}

PlayerState atRest(PlayerState state) {
    state.live.melee.cooldown_remaining = 0 * ns;
    return state;
}

AgentPresentation settled(PlayerState const& state) {
    AgentPresentation p;
    p.previous_slot = state.live.slots.current;
    return p;
}

void expectNear(Vec3<Length> const& want, Vec3<Length> const& got, Length tol = k_tol) {
    EXPECT_QUANTITY_NEAR(want.x, got.x, tol);
    EXPECT_QUANTITY_NEAR(want.y, got.y, tol);
    EXPECT_QUANTITY_NEAR(want.z, got.z, tol);
}

void expectNear(Vec3<double> const& want, Vec3<double> const& got, double tol = 1e-9) {
    EXPECT_NEAR(want.x, got.x, tol);
    EXPECT_NEAR(want.y, got.y, tol);
    EXPECT_NEAR(want.z, got.z, tol);
}

void expectSameBox(WeaponBoxPose const& want, WeaponBoxPose const& got) {
    expectNear(want.center, got.center);
    expectNear(want.forward, got.forward);
    expectNear(want.right, got.right);
    expectNear(want.up, got.up);
    expectNear(want.half_extents, got.half_extents);
}

void expectSameVec(Vec3<Length> const& a, Vec3<Length> const& b) {
    EXPECT_EQ(a.x.numerical_value_in(mm), b.x.numerical_value_in(mm));
    EXPECT_EQ(a.y.numerical_value_in(mm), b.y.numerical_value_in(mm));
    EXPECT_EQ(a.z.numerical_value_in(mm), b.z.numerical_value_in(mm));
}

void expectSameVec(Vec3<double> const& a, Vec3<double> const& b) {
    EXPECT_EQ(a.x, b.x);
    EXPECT_EQ(a.y, b.y);
    EXPECT_EQ(a.z, b.z);
}

void expectSameJoints(HumanArmPose const& a, HumanArmPose const& b) {
    expectSameVec(a.shoulder, b.shoulder);
    expectSameVec(a.elbow, b.elbow);
    expectSameVec(a.wrist, b.wrist);
}

void expectSameArm(HumanArmPose const& a, HumanArmPose const& b) {
    expectSameJoints(a, b);
    expectSameVec(a.hand_forward, b.hand_forward);
    expectSameVec(a.hand_up, b.hand_up);
    EXPECT_EQ(a.hold, b.hold);
    EXPECT_EQ(a.grip, b.grip);
    EXPECT_EQ(a.open_share, b.open_share);
}

void expectSameBone(BoneFrame const& a, BoneFrame const& b) {
    expectSameVec(a.origin, b.origin);
    expectSameVec(a.right, b.right);
    expectSameVec(a.forward, b.forward);
    expectSameVec(a.up, b.up);
}

// The left arm's holds the melee rest is checked on: ready (melee current), steady (small gun),
// the laser shown, and the heavy's large gun.
struct HoldCase {
    std::string what;
    PlayerState state;
};

std::vector<HoldCase> holdCases(suit::SuitType suit, weapon::WeaponType melee) {
    std::vector<HoldCase> out;
    out.push_back({"ready", meleeState(suit, melee, InventorySlot::k_melee)});
    PlayerState small = meleeState(suit, melee, InventorySlot::k_weapon_2);
    if (small.spawn.loadout.weapons[2] != weapon::WeaponType::k_none) {
        out.push_back({"small gun", small});
        PlayerState laser = small;
        laser.live.look.laser_on = true;
        laser.live.look.laser_warmup_ns = k_laser_warmup_ns;
        out.push_back({"laser", laser});
    }
    if (suit::describe(suit).capacity.large > 0) {
        out.push_back({"large gun", meleeState(suit, melee, InventorySlot::k_weapon_4)});
    }
    return out;
}

// The documented `R` and `G*` of meleeSlotBox: the rest box on the posed left forearm and the grip
// in a hand with `L`'s joints and the grab axes.
struct MeleeBoxes {
    HumanArmPose left;
    BoneFrame forearm;
    WeaponBoxPose rest;
    WeaponBoxPose grab;
};

MeleeBoxes meleeBoxes(PlayerState const& state, WeaponAim const& aim) {
    suit::SuitType const suit = state.spawn.suit_type;
    weapon::WeaponType const w = meleeOfState(state);
    HumanArmPose const left = humanArmPoses(state, aim, k_now, {}, settled(state)).left;
    BoneFrame const fb =
        forearmBone(torsoSkeletonPose(state, aim.frame, {}), left, BodySide::k_left);
    HumanArmPose bent = left;
    HandAxes const x = meleeGrabHandAxes(suit, fb);
    bent.hand_forward = x.forward;
    bent.hand_up = x.up;
    return {left, fb, meleeRestBox(suit, w, fb), meleeGripInHandBox(suit, w, bent)};
}

// --- meleeArcProgress / meleeStowProgress ---

TEST(MeleeArcProgressTest, IsZeroThroughTheGrabOneAtTheEndAndLinearBetween) {
    for (double const q : {0.0, k_melee_grab_end / 2.0, k_melee_grab_end}) {
        EXPECT_EQ(meleeArcProgress(q), 0.0) << q;
    }
    EXPECT_EQ(meleeArcProgress(1.0), 1.0);
    for (double const x : {0.25, 0.5, 0.75}) {
        EXPECT_NEAR(meleeArcProgress(k_melee_grab_end + (1.0 - k_melee_grab_end) * x), x, 1e-12)
            << x;
    }
    EXPECT_GT(k_melee_grab_end, 0.0);
    EXPECT_LT(k_melee_grab_end, 1.0);
}

TEST(MeleeStowProgressTest, IsNulloptAtRestAndWhileTheSwingRuns) {
    for (weapon::WeaponType const w : k_melee_weapons) {
        PlayerState const s = meleeState(suit::SuitType::k_medium, w, InventorySlot::k_weapon_2);
        EXPECT_FALSE(meleeStowProgress(atRest(s)).has_value()) << weapon::name(w);
        for (double const q : {0.0, k_melee_grab_end, 0.5, 0.999}) {
            PlayerState const swinging = atSwing(s, q);
            ASSERT_TRUE(meleeSwingProgress(swinging).has_value());
            EXPECT_FALSE(meleeStowProgress(swinging).has_value()) << weapon::name(w) << " " << q;
        }
    }
}

TEST(MeleeStowProgressTest, StartsAtZeroWhenTheSwingEndsAndHoldsOneAfterTheStowDuration) {
    for (weapon::WeaponType const w : k_melee_weapons) {
        SCOPED_TRACE(weapon::name(w));
        PlayerState const s = meleeState(suit::SuitType::k_medium, w, InventorySlot::k_weapon_2);
        std::int64_t const swing = toNanos(meleeOf(w).swing);
        std::int64_t const stow = toNanos(k_melee_stow_duration);
        PlayerState const at_end = atElapsed(s, swing);
        ASSERT_TRUE(meleeStowProgress(at_end).has_value());
        EXPECT_EQ(*meleeStowProgress(at_end), 0.0);
        EXPECT_EQ(*meleeSwingProgress(at_end), 1.0);
        std::optional<double> const half = meleeStowProgress(atElapsed(s, swing + stow / 2));
        ASSERT_TRUE(half.has_value());
        EXPECT_NEAR(*half, 0.5, 1e-9);
        for (std::int64_t const after :
             {swing + stow, swing + stow + 1, toNanos(meleeCooldown(w)) - 1}) {
            std::optional<double> const p = meleeStowProgress(atElapsed(s, after));
            ASSERT_TRUE(p.has_value()) << after;
            EXPECT_EQ(*p, 1.0) << after;
        }
        // The put-back fits the cooldown tail.
        EXPECT_GE(toNanos(meleeCooldown(w)) - swing, stow);
    }
}

// --- the put-back shares ---

void expectShareCurve(double (*f)(double), int sign) {
    double previous = f(0.0);
    for (double p = 1e-5; p <= 1.0 + 1e-9; p += 1e-5) {
        double const v = f(p);
        EXPECT_GE(v, 0.0) << p;
        EXPECT_LE(v, 1.0) << p;
        if (sign < 0) EXPECT_LE(v, previous) << p;
        EXPECT_LE(std::abs(v - previous), 2e-3) << p;
        previous = v;
    }
}

TEST(MeleeStowGripShareTest, IsOneUntilTheHandIsOpenZeroFromTheSlideEndAndContinuous) {
    for (double const p : {0.0, k_melee_stow_return_end, k_melee_stow_open_end}) {
        EXPECT_EQ(meleeStowGripShare(p), 1.0) << p;
    }
    for (double const p : {k_melee_stow_slide_end, 0.95, 1.0}) {
        EXPECT_EQ(meleeStowGripShare(p), 0.0) << p;
    }
    EXPECT_LT(meleeStowGripShare(k_melee_stow_open_end + 0.05), 1.0);
    EXPECT_GT(meleeStowGripShare(k_melee_stow_slide_end - 0.05), 0.0);
    expectShareCurve(meleeStowGripShare, -1);
}

TEST(MeleeStowOpenShareTest, OpensAfterTheReturnStaysOpenThroughTheSlideAndClosesByTheEnd) {
    for (double const p : {0.0, 0.25, k_melee_stow_return_end - 1e-9, 1.0, 1.2}) {
        EXPECT_EQ(meleeStowOpenShare(p), 0.0) << p;
    }
    for (double const p :
         {k_melee_stow_open_end, (k_melee_stow_open_end + k_melee_stow_slide_end) / 2.0}) {
        EXPECT_EQ(meleeStowOpenShare(p), 1.0) << p;
    }
    EXPECT_GT(meleeStowOpenShare((k_melee_stow_return_end + k_melee_stow_open_end) / 2.0), 0.0);
    EXPECT_LT(meleeStowOpenShare((k_melee_stow_return_end + k_melee_stow_open_end) / 2.0), 1.0);
    EXPECT_GT(meleeStowOpenShare((k_melee_stow_slide_end + 1.0) / 2.0), 0.0);
    EXPECT_LT(meleeStowOpenShare((k_melee_stow_slide_end + 1.0) / 2.0), 1.0);
    EXPECT_NEAR(meleeStowOpenShare(1.0 - 1e-7), 0.0, 1e-6);
    expectShareCurve(meleeStowOpenShare, 0);
}

TEST(MeleeStowBoundsTest, AreOrderedInsideThePutBack) {
    EXPECT_LT(0.0, k_melee_stow_return_end);
    EXPECT_LT(k_melee_stow_return_end, k_melee_stow_open_end);
    EXPECT_LT(k_melee_stow_open_end, k_melee_stow_slide_end);
    EXPECT_LT(k_melee_stow_slide_end, 1.0);
}

// --- meleeGripInHandBox ---

TEST(MeleeGripInHandBoxTest, LiesOnThePalmsInnerFaceAcrossTheHandAndMovesWithIt) {
    PlayerState const s = meleeState(suit::SuitType::k_medium, weapon::WeaponType::k_sword,
                                     InventorySlot::k_weapon_2);
    HumanArmPose const left = humanArmPoses(s, along(s, aimAt(0.0, 0.0)), k_now).left;
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : k_melee_weapons) {
            WeaponBoxPose const box = meleeGripInHandBox(suit, w, left);
            expectNear(cross(left.hand_forward, left.hand_up), box.forward);
            expectNear(left.hand_forward * -1.0, box.up);
            expectNear(left.hand_up * -1.0, box.right);
            expectNear(weaponFrameVec(weaponFoldedHalfExtents(w)), box.half_extents);
            // The face toward the palm (`+right` is `-hand_up`, so the `-right` face) lies on the
            // palm's inner face, `palm_half.up` below the palm centre along `-hand_up`.
            Vec3<Length> const face = box.center - box.right * box.half_extents.x;
            Vec3<Length> const palm = palmCenter(suit, left);
            EXPECT_QUANTITY_NEAR(dot(face - palm, left.hand_up),
                                 -MilliMeterF64{suitHand(suit).palm_half.up}, k_tol);
        }
    }
}

// --- meleeSlotBox and weaponBoxPoses' melee slot ---

// Criterion 7: with no swing and no put-back the melee slot's box is the rest box on the posed
// left forearm on every hold of the left arm.
TEST(MeleeSlotBoxTest, IsTheRestBoxOnThePosedLeftForearmOnEveryHold) {
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : k_melee_weapons) {
            for (HoldCase const& c : holdCases(suit, w)) {
                for (double const pitch : k_pitches_deg) {
                    SCOPED_TRACE(std::string(suit::name(suit)) + " " + c.what + " pitch " +
                                 std::to_string(pitch));
                    WeaponAim const aim = along(c.state, aimAt(25.0, pitch));
                    AgentPresentation const pres = settled(c.state);
                    BoneFrame const bone = posedSkeleton(c.state, aim, k_now, {}, pres)
                                               .bones[toUnderlying(Bone::k_left_forearm)];
                    WeaponBoxPose const rest = meleeRestBox(suit, w, bone);
                    expectSameBox(rest, meleeSlotBox(c.state, aim, k_now, {}, pres));
                    std::optional<WeaponBoxPose> const box =
                        weaponBoxPoses(c.state, aim, k_now, {},
                                       pres)[static_cast<std::size_t>(InventorySlot::k_melee)];
                    ASSERT_TRUE(box.has_value());
                    expectSameBox(rest, *box);
                    // A finished put-back (cooldown left, put-back progress 1) is the rest too.
                    PlayerState const done = atStow(c.state, 1.0);
                    ASSERT_EQ(meleeStowProgress(done), 1.0);
                    expectSameBox(rest, meleeSlotBox(done, aim, k_now, {}, pres));
                }
            }
        }
    }
}

// Criterion 8: at swing progress 0 the box is the rest box; through the grab it blends from the
// rest box to the grip in the bent hand by the draw's hand share of the grab's progress; at grab
// share 1 it is the grip in the drawn left hand.
TEST(MeleeSlotBoxTest, SlidesOffTheRailIntoTheGrabHandThroughTheGrab) {
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : k_melee_weapons) {
            for (double const pitch : {-45.0, 0.0, 45.0}) {
                PlayerState const base = meleeState(suit, w, InventorySlot::k_weapon_2);
                for (double const g : {0.0, 0.3, 0.5, 0.7, 0.9, 0.95}) {
                    PlayerState const s = atSwing(base, k_melee_grab_end * g);
                    double const q = *meleeSwingProgress(s);
                    ASSERT_LT(q, k_melee_grab_end);
                    SCOPED_TRACE(std::string(suit::name(suit)) + " " +
                                 std::string(weapon::name(w)) + " g " + std::to_string(g));
                    WeaponAim const aim = along(s, aimAt(0.0, pitch));
                    MeleeBoxes const b = meleeBoxes(s, aim);
                    WeaponBoxPose const got = meleeSlotBox(s, aim, k_now, {}, settled(s));
                    expectSameBox(
                        blendWeaponPose(b.rest, b.grab, sidearmDrawHandShare(q / k_melee_grab_end)),
                        got);
                    if (q == 0.0) expectSameBox(b.rest, got);
                    if (q / k_melee_grab_end >= k_sidearm_swing_end) {
                        expectSameBox(meleeGripInHandBox(suit, w, b.left), got);
                    }
                }
            }
        }
    }
}

// Criterion 9: through the arc the box is the blade at the arc's progress, and at the sim's reach
// once the blade is out.
TEST(MeleeSlotBoxTest, IsTheBladeAtTheArcsProgressThroughTheArc) {
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : k_melee_weapons) {
            PlayerState const base = meleeState(suit, w, InventorySlot::k_weapon_2);
            for (double const q : {k_melee_grab_end, 0.15, 0.4, 0.7, 0.99}) {
                PlayerState const s = atSwing(base, q);
                double const qs = *meleeSwingProgress(s);
                ASSERT_GE(qs, k_melee_grab_end);
                ASSERT_LT(qs, 1.0);
                SCOPED_TRACE(std::string(suit::name(suit)) + " q " + std::to_string(q));
                WeaponAim const aim = along(s, aimAt(10.0, 20.0));
                WeaponBoxPose const got = meleeSlotBox(s, aim, k_now, {}, settled(s));
                double const a = meleeArcProgress(qs);
                expectSameBox(meleeBladePose(s, a), got);
                if (a >= k_melee_extend_fraction) expectSameBox(meleeBladeReachPose(s, a), got);
                std::optional<WeaponBoxPose> const box =
                    weaponBoxPoses(s, aim, k_now, {},
                                   settled(s))[static_cast<std::size_t>(InventorySlot::k_melee)];
                ASSERT_TRUE(box.has_value());
                expectSameBox(got, *box);
            }
        }
    }
}

// Criterion 10: the put-back carries the grip in the returning hand, then slides it from the bent
// hand back onto the rail; from the slide's end on it is the rest box.
TEST(MeleeSlotBoxTest, PutsTheGripBackOntoTheRail) {
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : k_melee_weapons) {
            PlayerState const base = meleeState(suit, w, InventorySlot::k_weapon_2);
            for (double const p : {0.0, 0.25, 0.49, 0.5, 0.55, 0.6, 0.7, 0.8, 0.9, 0.95, 1.0}) {
                PlayerState const s = atStow(base, p);
                double const ps = *meleeStowProgress(s);
                SCOPED_TRACE(std::string(suit::name(suit)) + " p " + std::to_string(p));
                WeaponAim const aim = along(s, aimAt(-15.0, 0.0));
                MeleeBoxes const b = meleeBoxes(s, aim);
                WeaponBoxPose const got = meleeSlotBox(s, aim, k_now, {}, settled(s));
                if (ps < k_melee_stow_return_end) {
                    expectSameBox(meleeGripInHandBox(suit, w, b.left), got);
                } else if (ps < 1.0) {
                    expectSameBox(blendWeaponPose(b.rest, b.grab, meleeStowGripShare(ps)), got);
                }
                if (ps >= k_melee_stow_slide_end) expectSameBox(b.rest, got);
                if (ps >= k_melee_stow_return_end && ps <= k_melee_stow_open_end) {
                    expectSameBox(b.grab, got);
                }
            }
        }
    }
}

// --- humanArmPoses' melee rules ---

// The grab keeps the hold arm's shoulder, elbow and wrist exactly (so its forearm bone); the hand
// bends to the grab axes over the grab's first half and closes; it opens on the draw's schedule.
TEST(HumanArmPosesMeleeTest, TheGrabKeepsTheHoldsJointsAndTurnsTheHandToTheGrabAxes) {
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : k_melee_weapons) {
            for (HoldCase const& c : holdCases(suit, w)) {
                for (double const g : {0.0, 0.2, 0.5, 0.6, 0.9, 0.97}) {
                    PlayerState const s = atSwing(c.state, k_melee_grab_end * g);
                    double const gs = *meleeSwingProgress(s) / k_melee_grab_end;
                    ASSERT_LT(gs, 1.0);
                    SCOPED_TRACE(std::string(suit::name(suit)) + " " + c.what + " g " +
                                 std::to_string(gs));
                    WeaponAim const aim = along(s, aimAt(0.0, 30.0));
                    SkeletonPose const torso = torsoSkeletonPose(s, aim.frame, {});
                    HumanArmPose const hold =
                        humanArmPoses(atRest(s), aim, k_now, {}, settled(s)).left;
                    HumanArmPose const left = humanArmPoses(s, aim, k_now, {}, settled(s)).left;
                    BoneFrame const fb = forearmBone(torso, hold, BodySide::k_left);
                    expectSameJoints(hold, left);
                    expectSameBone(fb, forearmBone(torso, left, BodySide::k_left));
                    EXPECT_EQ(left.hold, HandHold::k_melee);
                    EXPECT_EQ(left.open_share, sidearmDrawOpenShare(gs));
                    if (gs >= k_sidearm_reach_end) {
                        HandAxes const x = meleeGrabHandAxes(suit, fb);
                        expectNear(x.forward, left.hand_forward);
                        expectNear(x.up, left.hand_up);
                        EXPECT_EQ(left.grip, HandGrip::k_fist);
                    } else {
                        EXPECT_EQ(left.grip, hold.grip);
                    }
                }
            }
        }
    }
}

// The put-back: from its half on the left arm has the hold's joints exactly; the hand keeps the
// grab axes until the slide ends and opens on its schedule; the end is the hold arm bit for bit.
TEST(HumanArmPosesMeleeTest, ThePutBackReturnsToTheHoldsJointsAndEndsOnTheHoldArm) {
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : k_melee_weapons) {
            for (HoldCase const& c : holdCases(suit, w)) {
                for (double const p : {0.0, 0.3, 0.5, 0.55, 0.75, 0.9, 0.95, 1.0}) {
                    PlayerState const s = atStow(c.state, p);
                    double const ps = *meleeStowProgress(s);
                    SCOPED_TRACE(std::string(suit::name(suit)) + " " + c.what + " p " +
                                 std::to_string(ps));
                    WeaponAim const aim = along(s, aimAt(0.0, -30.0));
                    SkeletonPose const torso = torsoSkeletonPose(s, aim.frame, {});
                    HumanArmPose const hold =
                        humanArmPoses(atRest(s), aim, k_now, {}, settled(s)).left;
                    HumanArmPose const left = humanArmPoses(s, aim, k_now, {}, settled(s)).left;
                    BoneFrame const fb = forearmBone(torso, hold, BodySide::k_left);
                    if (ps >= 1.0) {
                        expectSameArm(hold, left);
                        continue;
                    }
                    EXPECT_EQ(left.hold, HandHold::k_melee);
                    if (ps < k_melee_stow_return_end) {
                        EXPECT_EQ(left.open_share, 0.0);
                        EXPECT_EQ(left.grip, HandGrip::k_fist);
                        continue;
                    }
                    expectSameJoints(hold, left);
                    expectSameBone(fb, forearmBone(torso, left, BodySide::k_left));
                    EXPECT_EQ(left.open_share, meleeStowOpenShare(ps));
                    if (ps < k_melee_stow_slide_end) {
                        HandAxes const x = meleeGrabHandAxes(suit, fb);
                        expectSameVec(x.forward, left.hand_forward);
                        expectSameVec(x.up, left.hand_up);
                        EXPECT_EQ(left.grip, HandGrip::k_fist);
                    } else {
                        EXPECT_EQ(left.grip, hold.grip);
                    }
                }
                // With the cooldown over (`meleeStowProgress` nullopt) the left arm is the hold's.
                WeaponAim const aim = along(c.state, aimAt(0.0, -30.0));
                expectSameArm(humanArmPoses(atRest(c.state), aim, k_now, {}, settled(c.state)).left,
                              humanArmPoses(c.state, aim, k_now, {}, settled(c.state)).left);
            }
        }
    }
}

// The left arm's open share is in [0, 1], and 0 outside the grab and the put-back (in the arc and
// with no swing).
TEST(HumanArmPosesMeleeTest, TheLeftHandOnlyOpensInTheGrabAndThePutBack) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const base =
            meleeState(suit, weapon::WeaponType::k_sword, InventorySlot::k_weapon_2);
        WeaponAim const aim = along(base, aimAt(0.0, 0.0));
        std::int64_t const swing = toNanos(meleeOf(weapon::WeaponType::k_sword).swing);
        std::int64_t const end = swing + toNanos(k_melee_stow_duration);
        for (std::int64_t e = 0; e <= end + 5'000'000; e += 1'000'000) {
            PlayerState const s = atElapsed(base, e);
            HumanArmPose const left = humanArmPoses(s, aim, k_now, {}, settled(s)).left;
            EXPECT_GE(left.open_share, 0.0) << e;
            EXPECT_LE(left.open_share, 1.0) << e;
            std::optional<double> const q = meleeSwingProgress(s);
            std::optional<double> const p = meleeStowProgress(s);
            bool const grab = q.has_value() && *q < k_melee_grab_end;
            bool const put_back = p.has_value() && *p < 1.0;
            if (!grab && !put_back) EXPECT_EQ(left.open_share, 0.0) << e;
        }
        EXPECT_EQ(humanArmPoses(atRest(base), aim, k_now, {}, settled(base)).left.open_share, 0.0);
    }
}

// The right arm never depends on the melee state.
TEST(HumanArmPosesMeleeTest, TheRightArmNeverDependsOnTheMeleeState) {
    for (suit::SuitType const suit : k_suits) {
        for (HoldCase const& c : holdCases(suit, weapon::WeaponType::k_sword)) {
            WeaponAim const aim = along(c.state, aimAt(-20.0, 15.0));
            HumanArmPose const rest =
                humanArmPoses(atRest(c.state), aim, k_now, {}, settled(c.state)).right;
            for (double const q : {0.0, 0.05, 0.5, 0.99}) {
                expectSameArm(
                    rest,
                    humanArmPoses(atSwing(c.state, q), aim, k_now, {}, settled(c.state)).right);
            }
            for (double const p : {0.0, 0.5, 0.95, 1.0}) {
                expectSameArm(
                    rest,
                    humanArmPoses(atStow(c.state, p), aim, k_now, {}, settled(c.state)).right);
            }
        }
    }
}

// Criterion 11: settled, no reload, no swing in flight and no put-back running, the arms are
// settledHoldArms' bit for bit (a finished put-back with cooldown left included); the right arm
// only while no hand gun is kept in the carry.
TEST(HumanArmPosesMeleeTest, AreTheSettledHoldArmsWheneverNoMeleeRuleApplies) {
    for (suit::SuitType const suit : k_suits) {
        for (HoldCase const& c : holdCases(suit, weapon::WeaponType::k_sword)) {
            for (double const pitch : k_pitches_deg) {
                for (PlayerState const& s : {atRest(c.state), atStow(c.state, 1.0)}) {
                    SCOPED_TRACE(std::string(suit::name(suit)) + " " + c.what + " pitch " +
                                 std::to_string(pitch));
                    WeaponAim const aim = along(s, aimAt(50.0, pitch));
                    HumanArmPoses const got = humanArmPoses(s, aim, k_now, {}, settled(s));
                    HumanArmPoses const want = settledHoldArms(
                        s, aim,
                        firingWeaponPose(s, aim, static_cast<InventorySlot>(s.live.slots.current)));
                    expectSameArm(want.left, got.left);
                    if (!carriedHandSlot(s, settled(s)).has_value()) {
                        expectSameArm(want.right, got.right);
                    }
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
