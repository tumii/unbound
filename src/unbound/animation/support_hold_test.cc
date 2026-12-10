/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The left hand's support on a side arm (animation/steady_hold.hpp's supportHandTarget and
// supportMargin, human_arm_pose.hpp's eased support of settledHoldArms and humanArmPoses, and the
// side-arm put-away's left-hand turn), plus the light suit drawing its pistol end to end. No
// support interval, tilt value or reach value is pinned: pitches are read from the shipped table.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/grip_point.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/modelling/suit/steady_pitch.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr double k_deg = std::numbers::pi / 180.0;
constexpr MilliMeterF64 k_tol = 1e-6 * mm;
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr InventorySlot k_side_slot = InventorySlot::k_weapon_1;
constexpr InventorySlot k_small_slot = InventorySlot::k_weapon_2;
constexpr InventorySlot k_empty_slot = InventorySlot::k_weapon_4;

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

std::vector<weapon::WeaponType> sideArms() {
    std::vector<weapon::WeaponType> out;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (weapon::describe(w).category == Category::k_side_arm) out.push_back(w);
    }
    return out;
}

// `v` turned by `angle` about the unit `axis` (Rodrigues).
Vec3<double> turned(Vec3<double> const& v, Vec3<double> const& axis, double angle) {
    return v * std::cos(angle) + cross(axis, v) * std::sin(angle) +
           axis * (dot(axis, v) * (1.0 - std::cos(angle)));
}

// A rigid motion of world space: turn about `axis` through the origin, then shift.
struct Rigid {
    Vec3<double> axis;
    double angle;
    Vec3<Length> shift;
    Vec3<double> dir(Vec3<double> const& v) const { return turned(v, axis, angle); }
    Vec3<Length> point(Vec3<Length> const& p) const {
        Vec3<double> const q =
            turned(Vec3<double>{p.x.numerical_value_in(mm), p.y.numerical_value_in(mm),
                                p.z.numerical_value_in(mm)},
                   axis, angle);
        return Vec3<Length>{q.x * mm, q.y * mm, q.z * mm} + shift;
    }
    WeaponBoxPose box(WeaponBoxPose b) const {
        b.center = point(b.center);
        b.forward = dir(b.forward);
        b.right = dir(b.right);
        b.up = dir(b.up);
        return b;
    }
};

constexpr Rigid k_generic{
    .axis = {0.36, -0.48, 0.8}, .angle = 1.3, .shift = {250.0 * mm, -80.0 * mm, 40.0 * mm}};
constexpr Rigid k_other{
    .axis = {0.0, 0.6, 0.8}, .angle = -0.7, .shift = {-90.0 * mm, 310.0 * mm, -55.0 * mm}};

// A generic box pose: an axis-aligned box at (400, -120, 1300) mm moved by `k_generic`.
WeaponBoxPose genericBox() {
    WeaponBoxPose b;
    b.center = Vec3<Length>{400.0 * mm, -120.0 * mm, 1300.0 * mm};
    b.forward = {0.0, 1.0, 0.0};
    b.right = {1.0, 0.0, 0.0};
    b.up = {0.0, 0.0, 1.0};
    b.half_extents = Vec3<Length>{20.0 * mm, 60.0 * mm, 150.0 * mm};
    return k_generic.box(b);
}

Length reachOf(suit::SuitType suit) {
    auto const& body = suitGeometry(suit).body_proportions;
    return MilliMeterF64{body.upper_arm_length + body.forearm_length};
}

Vec3<Length> wristOf(suit::SuitType suit, detail::HandTarget const& t) {
    return t.palm - t.forward * detail::wristToPalm(suit);
}

// --- supportHandTarget ---

TEST(SupportHandTargetTest, AxesAreUnitOrthogonalWithUpAlongTheGunsLeft) {
    WeaponBoxPose const b = genericBox();
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            detail::HandTarget const t = supportHandTarget(suit, b, w);
            SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)));
            EXPECT_NEAR(magnitude(t.forward), 1.0, 1e-9);
            EXPECT_NEAR(magnitude(t.up), 1.0, 1e-9);
            EXPECT_NEAR(dot(t.forward, t.up), 0.0, 1e-9);
            expectNear(b.right * -1.0, t.up);
        }
    }
}

TEST(SupportHandTargetTest, ForwardIsTurnedUpFromTheBarrelByTheSupportTilt) {
    WeaponBoxPose const b = genericBox();
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            detail::HandTarget const t = supportHandTarget(suit, b, w);
            SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)));
            EXPECT_NEAR(std::acos(std::clamp(dot(t.forward, b.forward), -1.0, 1.0)),
                        k_support_tilt_deg * k_deg, 1e-9);
            EXPECT_GT(dot(t.forward, b.up), 0.0);
        }
    }
}

TEST(SupportHandTargetTest, ThePalmLiesBesideTheRightPalmOnTheGunsLeftBeyondTheRightFingers) {
    WeaponBoxPose const b = genericBox();
    for (suit::SuitType const suit : k_suits) {
        HandGeometry const& hand = suitHand(suit);
        Length const thickness =
            MilliMeterF64{hand.digits[static_cast<std::size_t>(Digit::k_index)].half_thickness};
        Length const gap =
            (MilliMeterF64{k_weapon_trigger_half_extents.right + hand.palm_half.up} * 2.0) +
            (thickness * 2.0) + k_support_hand_gap;
        for (weapon::WeaponType const w : sideArms()) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)));
            detail::HandTarget const t = supportHandTarget(suit, b, w);
            Vec3<Length> const right_palm = gripPalmPoint(b, w, suit, BodySide::k_right);
            expectNear(right_palm - b.right * gap, t.palm);
            EXPECT_EQ(t.grip, HandGrip::k_fist);
        }
    }
}

TEST(SupportHandTargetTest, MovesRigidlyWithTheGripBox) {
    WeaponBoxPose const b = genericBox();
    WeaponBoxPose const moved = k_other.box(b);
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)));
            detail::HandTarget const t = supportHandTarget(suit, b, w);
            detail::HandTarget const m = supportHandTarget(suit, moved, w);
            expectNear(k_other.point(t.palm), m.palm);
            expectNear(k_other.dir(t.forward), m.forward);
            expectNear(k_other.dir(t.up), m.up);
            EXPECT_EQ(t.grip, m.grip);
        }
    }
}

// --- supportMargin ---

TEST(SupportMarginTest, IsTheReachShareMinusTheShoulderToSupportWristDistance) {
    WeaponBoxPose const b = genericBox();
    Vec3<double> const away = normalized(Vec3<double>{-0.3, -0.8, 0.5});
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w : sideArms()) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)));
            Vec3<Length> const wrist = wristOf(suit, supportHandTarget(suit, b, w));
            Length const share = reachOf(suit) * k_steady_reach_fraction;
            // Near: inside the share by 30 mm.
            MilliMeterF64 const near =
                supportMargin(suit, b, w, wrist + away * (share - 30.0 * mm));
            EXPECT_QUANTITY_NEAR(MilliMeterF64{30.0 * mm}, near, k_tol);
            EXPECT_GT(near, 0.0 * mm);
            // At the share.
            EXPECT_QUANTITY_NEAR(MilliMeterF64{0.0 * mm},
                                 supportMargin(suit, b, w, wrist + away * share), k_tol);
            // Beyond by 30 mm.
            MilliMeterF64 const beyond =
                supportMargin(suit, b, w, wrist + away * (share + 30.0 * mm));
            EXPECT_QUANTITY_NEAR(MilliMeterF64{-30.0 * mm}, beyond, k_tol);
            EXPECT_LT(beyond, 0.0 * mm);
        }
    }
}

// --- the settled support ---

// `suit` with the sword, `side_arm` in weapon 1, its first small gun in weapon 2 (each only if the
// suit carries that class), `current` held, at view yaw 0 and `pitch_deg`.
PlayerState holding(suit::SuitType suit, InventorySlot current, double pitch_deg,
                    weapon::WeaponType side_arm = weapon::WeaponType::k_pistol) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.spawn.loadout.weapons = game::defaultLoadout(suit).weapons;
    state.spawn.loadout.weapons.fill(weapon::WeaponType::k_none);
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_sword;
    state.spawn.loadout.weapons[static_cast<std::size_t>(k_side_slot)] = side_arm;
    state.spawn.loadout.weapons[static_cast<std::size_t>(k_small_slot)] =
        game::defaultLoadout(suit).weapons[static_cast<std::size_t>(k_small_slot)];
    state.live.slots.current = static_cast<std::uint8_t>(current);
    state.live.look.view_pitch = pitchToQuantum(pitch_deg * k_deg);
    return state;
}

WeaponAim aimOf(PlayerState const& state) {
    Vec3<double> const view = aimDirFromYawPitch(0.0, steadyViewPitchDeg(state) * k_deg);
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

AgentPresentation settledPresentation(PlayerState const& state) {
    AgentPresentation p;
    p.previous_slot = state.live.slots.current;
    return p;
}

HumanArmPoses posed(PlayerState const& state, AgentPresentation const& presentation,
                    TickPoint now = k_now) {
    return humanArmPoses(state, aimOf(state), now, BodyMotion{}, presentation);
}

detail::HandTarget support(PlayerState const& state, InventorySlot slot = k_side_slot) {
    return supportHandTarget(state.spawn.suit_type, firingWeaponPose(state, aimOf(state), slot),
                             state.spawn.loadout.weapons[static_cast<std::size_t>(slot)]);
}

// The ready left arm of `state` (holding a side arm or a small gun): settledHoldArms with no
// support or steady interval (`w == 0`, the ready pose exactly).
HumanArmPose readyLeft(PlayerState const& state) {
    WeaponAim const aim = aimOf(state);
    return settledHoldArms(
               state, aim,
               firingWeaponPose(state, aim, static_cast<InventorySlot>(state.live.slots.current)),
               k_no_steady_pitch, BodyMotion{})
        .left;
}

void expectSameArm(HumanArmPose const& want, HumanArmPose const& got, Length tol = k_tol) {
    EXPECT_EQ(want.hold, got.hold);
    EXPECT_EQ(want.grip, got.grip);
    expectNear(want.shoulder, got.shoulder, tol);
    expectNear(want.elbow, got.elbow, tol);
    expectNear(want.wrist, got.wrist, tol);
    expectNear(want.hand_forward, got.hand_forward, 1e-6);
    expectNear(want.hand_up, got.hand_up, 1e-6);
}

TEST(SettledSupportTest, ALightPistolAtLevelAimIsSupportedByTheLeftHand) {
    PlayerState const state = holding(suit::SuitType::k_light, k_side_slot, 0.0);
    WeaponAim const aim = aimOf(state);
    HumanArmPoses const settled =
        settledHoldArms(state, aim, firingWeaponPose(state, aim, k_side_slot), BodyMotion{});
    HumanArmPoses const arms = posed(state, settledPresentation(state));
    detail::HandTarget const t = support(state);
    for (HumanArmPose const& left : {settled.left, arms.left}) {
        EXPECT_EQ(left.hold, HandHold::k_support);
        EXPECT_EQ(left.grip, HandGrip::k_fist);
        expectNear(t.palm, palmCenter(suit::SuitType::k_light, left));
    }
}

TEST(SettledSupportTest, TheShownLaserTakesTheLeftArmOffTheSupport) {
    PlayerState state = holding(suit::SuitType::k_light, k_side_slot, 0.0);
    state.live.look.laser_on = true;
    state.live.look.laser_warmup_ns = k_laser_warmup_ns;
    ASSERT_TRUE(laserShown(state));
    EXPECT_EQ(posed(state, settledPresentation(state)).left.hold, HandHold::k_laser);
}

TEST(SettledSupportTest, AHeavyPistolAtLevelAimIsSupportedByTheLeftHand) {
    PlayerState const state = holding(suit::SuitType::k_heavy, k_side_slot, 0.0);
    EXPECT_EQ(posed(state, settledPresentation(state)).left.hold, HandHold::k_support);
}

// Above the heavy pistol's support row and its release band (read from the shipped table).
TEST(SettledSupportTest, AboveTheRowsReleaseBandTheHeavyPistolKeepsTheLeftArmReady) {
    SteadyPitchInterval const row =
        steadyPitchInterval(suit::SuitType::k_heavy, weapon::WeaponType::k_pistol);
    ASSERT_LE(row.min_deg, row.max_deg);
    double const pitch = row.max_deg + k_steady_release_pitch_band + 1.0;
    if (pitch > 89.0) GTEST_SKIP() << "the row reaches the highest view pitch";
    PlayerState const state = holding(suit::SuitType::k_heavy, k_side_slot, pitch);
    HumanArmPose const left = posed(state, settledPresentation(state)).left;
    EXPECT_EQ(left.hold, HandHold::k_ready);
    expectSameArm(readyLeft(state), left);
}

TEST(SettledSupportTest, BelowTheRowsReleaseBandTheLightPistolIsHeldOneHanded) {
    SteadyPitchInterval const row =
        steadyPitchInterval(suit::SuitType::k_light, weapon::WeaponType::k_pistol);
    ASSERT_LE(row.min_deg, row.max_deg);
    double const pitch = row.min_deg - k_steady_release_pitch_band - 1.0;
    if (pitch < -89.0) GTEST_SKIP() << "the row reaches the lowest view pitch";
    PlayerState const state = holding(suit::SuitType::k_light, k_side_slot, pitch);
    HumanArmPose const left = posed(state, settledPresentation(state)).left;
    EXPECT_EQ(left.hold, HandHold::k_ready);
    expectSameArm(readyLeft(state), left);
}

// Distance from `p` to the line through `a` and `b`.
Length offLine(Vec3<Length> const& p, Vec3<Length> const& a, Vec3<Length> const& b) {
    Vec3<double> const d = normalized(b - a);
    Vec3<Length> const r = p - a;
    return magnitude(r - d * dot(r, d));
}

TEST(SettledSupportTest, InsideTheBandAtTheRowsEndTheMediumPistolEasesBetweenReadyAndSupport) {
    SteadyPitchInterval const row =
        steadyPitchInterval(suit::SuitType::k_medium, weapon::WeaponType::k_pistol);
    ASSERT_LE(row.min_deg, row.max_deg);
    // The support weight as the hold computes it: the reach weight and the pitch weight.
    auto const weight_at = [&row](double pitch) {
        PlayerState const state = holding(suit::SuitType::k_medium, k_side_slot, pitch);
        HumanArmPose const left = posed(state, settledPresentation(state)).left;
        return std::min(
            steadyWeight(supportMargin(suit::SuitType::k_medium,
                                       firingWeaponPose(state, aimOf(state), k_side_slot),
                                       weapon::WeaponType::k_pistol, left.shoulder)),
            steadyPitchWeight(row, steadyViewPitchDeg(state)));
    };
    // One pitch with 0 < w < 1/2 and one with 1/2 <= w < 1, found on a sweep around the row.
    std::optional<double> low_pitch;
    std::optional<double> high_pitch;
    double const from = std::max(-89.0, row.min_deg - k_steady_release_pitch_band);
    double const to = std::min(89.0, row.max_deg + k_steady_release_pitch_band);
    for (double p = from; p <= to && !(low_pitch && high_pitch); p += 0.1) {
        double const w = weight_at(p);
        if (w > 0.0 && w < 0.5 && !low_pitch) low_pitch = p;
        if (w >= 0.5 && w < 1.0 && !high_pitch) high_pitch = p;
    }
    ASSERT_TRUE(low_pitch.has_value());
    ASSERT_TRUE(high_pitch.has_value());
    for (double const pitch : {*low_pitch, *high_pitch}) {
        PlayerState const state = holding(suit::SuitType::k_medium, k_side_slot, pitch);
        HumanArmPose const left = posed(state, settledPresentation(state)).left;
        detail::HandTarget const t = support(state);
        double const w = weight_at(pitch);
        SCOPED_TRACE("pitch " + std::to_string(pitch) + " w " + std::to_string(w));
        EXPECT_EQ(left.hold, w >= 0.5 ? HandHold::k_support : HandHold::k_ready);
        Vec3<Length> const ready_palm = palmCenter(suit::SuitType::k_medium, readyLeft(state));
        Vec3<Length> const palm = palmCenter(suit::SuitType::k_medium, left);
        Length const span = magnitude(t.palm - ready_palm);
        EXPECT_GT(magnitude(palm - ready_palm), 0.0 * mm);
        EXPECT_GT(magnitude(palm - t.palm), 0.0 * mm);
        EXPECT_QUANTITY_NEAR(span, magnitude(palm - ready_palm) + magnitude(palm - t.palm),
                             0.01 * mm);
        EXPECT_LT(offLine(palm, ready_palm, t.palm), 0.01 * mm);
    }
}

TEST(SettledSupportTest, ARunningPistolReloadStillHoldsTheReloadTarget) {
    PlayerState state = holding(suit::SuitType::k_light, k_side_slot, 0.0);
    state.live.slots.magazine_reload_remaining[static_cast<std::size_t>(k_side_slot)] =
        magazineReload(weapon::WeaponType::k_pistol) / 2;
    HumanArmPose const left = posed(state, settledPresentation(state)).left;
    EXPECT_EQ(left.hold, HandHold::k_reload);
    EXPECT_GT(magnitude(palmCenter(suit::SuitType::k_light, left) - support(state).palm), 1.0 * mm);
}

// The reload starts from the settled support (its N), not from the ready pose.
TEST(SettledSupportTest, APistolReloadStartsFromTheSettledSupport) {
    PlayerState state = holding(suit::SuitType::k_light, k_side_slot, 0.0);
    detail::HandTarget const t = support(state);
    state.live.slots.magazine_reload_remaining[static_cast<std::size_t>(k_side_slot)] =
        magazineReload(weapon::WeaponType::k_pistol) - (1 * ns);
    HumanArmPose const left = posed(state, settledPresentation(state)).left;
    EXPECT_EQ(left.hold, HandHold::k_reload);
    expectNear(t.palm, palmCenter(suit::SuitType::k_light, left), 0.01 * mm);
}

// --- the side-arm put-away's left hand ---

struct Switch {
    PlayerState state;
    AgentPresentation presentation;
};

// `suit` switched from `from` to `to` at `k_now`, view pitch `pitch_deg`.
Switch switched(suit::SuitType suit, InventorySlot from, InventorySlot to, double pitch_deg = 0.0) {
    Switch s{holding(suit, to, pitch_deg), {}};
    s.state.live.slots.switched_at = k_now;
    s.presentation.previous_slot = static_cast<std::uint8_t>(from);
    return s;
}

TickPoint atMs(std::int64_t ms) { return k_now + ms * 1'000'000 * ns; }

TEST(SupportPutAwayTest, TheFirstTickShowsTheSettledSupport) {
    PlayerState const settled = holding(suit::SuitType::k_light, k_side_slot, 0.0);
    HumanArmPose const before = posed(settled, settledPresentation(settled)).left;
    ASSERT_EQ(before.hold, HandHold::k_support);
    Switch const s = switched(suit::SuitType::k_light, k_side_slot, k_small_slot);
    HumanArmPose const first = posed(s.state, s.presentation, k_now).left;
    EXPECT_EQ(first.hold, HandHold::k_support);
    expectNear(support(settled).palm, palmCenter(suit::SuitType::k_light, first));
}

TEST(SupportPutAwayTest, TheLeftHandTurnsOffTheSupportOverTheSwingBack) {
    suit::SuitType const suit = suit::SuitType::k_light;
    PlayerState const settled = holding(suit, k_side_slot, 0.0);
    Vec3<Length> const s_out = support(settled).palm;
    Switch const s = switched(suit, k_side_slot, k_small_slot);
    // The same draw from an empty slot: no side-arm put-away, the other rules alone.
    Switch const plain = switched(suit, k_empty_slot, k_small_slot);
    int between = 0;
    int after = 0;
    for (std::int64_t ms = 0;; ++ms) {
        TickPoint const now = atMs(ms);
        if (slotSwitchProgress(s.state, now) >= 1.0 &&
            slotStowProgress(s.state, s.presentation, now) >= 1.0) {
            break;
        }
        ASSERT_EQ(slotSwitchProgress(s.state, now), slotSwitchProgress(plain.state, now));
        double const t_s = slotStowProgress(s.state, s.presentation, now);
        HumanArmPose const left = posed(s.state, s.presentation, now).left;
        HumanArmPose const other = posed(plain.state, plain.presentation, now).left;
        SCOPED_TRACE("t_s " + std::to_string(t_s));
        if (t_s >= k_sidearm_swing_back_end) {
            ++after;
            expectSameArm(other, left);
        } else if (t_s > 0.0) {
            ++between;
            double const share = t_s / k_sidearm_swing_back_end;
            Vec3<Length> const t_left = palmCenter(suit, other);
            expectNear(s_out + (t_left - s_out) * share, palmCenter(suit, left), 0.01 * mm);
        }
        if (ms > 10'000) {
            ADD_FAILURE() << "the switch never ends";
            break;
        }
    }
    EXPECT_GT(between, 0);
    EXPECT_GT(after, 0);
}

// A view pitch below the heavy pistol's support row and its release band, where the heavy's
// incoming tube gun steadies (both read from the shipped table).
TEST(SupportPutAwayTest, FromAHeavyPistolTheFirstTickShowsTheReadyPose) {
    SteadyPitchInterval const row =
        steadyPitchInterval(suit::SuitType::k_heavy, weapon::WeaponType::k_pistol);
    ASSERT_LE(row.min_deg, row.max_deg);
    double const pitch = row.min_deg - k_steady_release_pitch_band - 1.0;
    SteadyPitchInterval const incoming = steadyPitchInterval(
        suit::SuitType::k_heavy, game::defaultLoadout(suit::SuitType::k_heavy)
                                     .weapons[static_cast<std::size_t>(k_small_slot)]);
    if (pitch < -89.0 || pitch < incoming.min_deg + k_steady_release_pitch_band) {
        GTEST_SKIP() << "no pitch below the pistol's row where the incoming gun steadies";
    }
    PlayerState const settled = holding(suit::SuitType::k_heavy, k_side_slot, pitch);
    ASSERT_EQ(posed(settled, settledPresentation(settled)).left.hold, HandHold::k_ready);
    Switch const s = switched(suit::SuitType::k_heavy, k_side_slot, k_small_slot, pitch);
    HumanArmPose const first = posed(s.state, s.presentation, k_now).left;
    // The hand is on the ready target and the elbow within 2 mm of the ready elbow.
    HumanArmPose const ready = readyLeft(s.state);
    EXPECT_EQ(first.hold, HandHold::k_ready);
    EXPECT_EQ(first.grip, ready.grip);
    expectNear(ready.wrist, first.wrist);
    expectNear(ready.hand_forward, first.hand_forward, 1e-6);
    expectNear(ready.hand_up, first.hand_up, 1e-6);
    EXPECT_LE(magnitude(first.elbow - ready.elbow), 2.0 * mm);
    // Its end T_left (hold k_steady) counts as off the ready pose, so the arm is solved toward
    // the ready target (left_eased), not the ready pose: both segments keep the suit's lengths.
    auto const& body = suitGeometry(suit::SuitType::k_heavy).body_proportions;
    EXPECT_QUANTITY_NEAR(MilliMeterF64{body.upper_arm_length},
                         magnitude(first.elbow - first.shoulder), 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(MilliMeterF64{body.forearm_length}, magnitude(first.wrist - first.elbow),
                         1e-6 * mm);
}

// --- smoke ---

TEST(SupportSmokeTest, ALightDrawsItsPistolOntoTheSupportAndReleasesItWithoutAJump) {
    suit::SuitType const suit = suit::SuitType::k_light;
    PlayerState const on_small = holding(suit, k_small_slot, 0.0);
    HumanArmPose const small_left = posed(on_small, settledPresentation(on_small)).left;

    // The draw from the disc launcher.
    Switch const in = switched(suit, k_small_slot, k_side_slot);
    PlayerState const settled = holding(suit, k_side_slot, 0.0);
    Vec3<Length> const support_palm = support(settled).palm;
    HumanArmPose const start = posed(in.state, in.presentation, k_now).left;
    expectNear(palmCenter(suit, small_left), palmCenter(suit, start), 1.0 * mm);
    // The left hand first puts the disc launcher on its tube (the outgoing tube rule), then turns
    // back toward the support: once the pistol is drawn, its palm only nears the support.
    std::int64_t end_ms = -1;
    int returning = 0;
    std::optional<Length> last;
    for (std::int64_t ms = 0; ms < 10'000; ++ms) {
        TickPoint const now = atMs(ms);
        double const t = slotSwitchProgress(in.state, now);
        double const t_out = tubeOutgoingProgress(in.state, now);
        if (t >= 1.0 && t_out >= 1.0) {
            end_ms = ms;
            break;
        }
        if (t < 1.0 || t_out < k_hand_back_end) continue;
        Length const d =
            magnitude(palmCenter(suit, posed(in.state, in.presentation, now).left) - support_palm);
        if (last.has_value()) EXPECT_LE(d, *last + k_tol) << "t_out " << t_out;
        last = d;
        ++returning;
    }
    ASSERT_GT(end_ms, 0);
    EXPECT_GT(returning, 1);
    HumanArmPose const drawn = posed(in.state, in.presentation, atMs(end_ms)).left;
    EXPECT_EQ(drawn.hold, HandHold::k_support);
    expectNear(support_palm, palmCenter(suit, drawn));

    // Drawing the disc launcher again: the hand leaves the support where it was, then turns off it
    // in even steps.
    Switch const out = switched(suit, k_side_slot, k_small_slot);
    HumanArmPose const first = posed(out.state, out.presentation, k_now).left;
    expectNear(palmCenter(suit, drawn), palmCenter(suit, first), 0.01 * mm);
    std::vector<Vec3<Length>> palms;
    for (std::int64_t ms = 0; ms < 10'000; ++ms) {
        if (slotStowProgress(out.state, out.presentation, atMs(ms)) >= k_sidearm_swing_back_end) {
            break;
        }
        palms.push_back(palmCenter(suit, posed(out.state, out.presentation, atMs(ms)).left));
    }
    ASSERT_GE(palms.size(), 3U);
    double largest = 0.0;
    double sum = 0.0;
    for (std::size_t i = 1; i < palms.size(); ++i) {
        double const step = magnitude(palms[i] - palms[i - 1]).numerical_value_in(mm);
        largest = std::max(largest, step);
        sum += step;
    }
    double const mean = sum / static_cast<double>(palms.size() - 1);
    EXPECT_LE(largest, 3.0 * mean + 1e-9) << "largest 1 ms palm step " << largest << " mm";
}

}  // namespace
}  // namespace unbound
