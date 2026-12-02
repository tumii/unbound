/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Both hands on the held-out speed lance: speedLanceHands (axes, palm offsets, grip spacing,
// shoulder and body covariance, near vertical), humanArmPoses' lance rule, the reload, gun,
// side-arm, large-arm and utility-arm rests while it is out. Relations only: every distance is read
// off the named constants and the suit tables.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>

#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/large_arm_pose.hpp"
#include "src/unbound/animation/speed_lance_pose.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/speed_lance.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr auto k_melee_slot = static_cast<std::size_t>(InventorySlot::k_melee);
constexpr auto k_arm_slot = static_cast<std::size_t>(InventorySlot::k_arm);
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr std::array<suit::SuitType, 3> k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                                                suit::SuitType::k_heavy};
inline constexpr MilliMeterF64 k_exact = 1e-6 * mm;
inline constexpr MilliMeterF64 k_line_tol = 0.01 * mm;
constexpr double k_axis_tol = 1e-9;

double rad(double deg) { return deg * std::numbers::pi / 180.0; }

// `suit`'s default loadout with the speed lance in the melee slot, held out (or not) with the
// cooldown a commit tick leaves.
PlayerState agent(suit::SuitType suit, bool out = true) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    state.spawn.loadout.weapons[k_melee_slot] = WeaponType::k_speed_lance;
    state.live.melee.deployed = out;
    state.live.melee.cooldown_remaining =
        out ? meleeCooldown(WeaponType::k_speed_lance) : NanosecondI64{0 * ns};
    return state;
}

void look(PlayerState& state, double yaw_rad, double pitch_deg) {
    state.live.look.view_yaw = yawToQuantum(yaw_rad);
    state.live.look.view_pitch = pitchToQuantum(rad(pitch_deg));
}

void setCurrent(PlayerState& state, InventorySlot slot) {
    state.live.slots.current = static_cast<std::uint8_t>(slot);
}

std::optional<InventorySlot> slotHolding(PlayerState const& state, WeaponType w) {
    for (std::size_t i = 1; i < k_arm_slot; ++i) {
        if (state.spawn.loadout.weapons[i] == w) return static_cast<InventorySlot>(i);
    }
    return std::nullopt;
}

std::optional<InventorySlot> tubeSlot(PlayerState const& state) {
    for (std::size_t i = 1; i < k_arm_slot; ++i) {
        auto const slot = static_cast<InventorySlot>(i);
        if (state.spawn.loadout.weapons[i] != WeaponType::k_none &&
            tubeSlotOf(state, slot).has_value()) {
            return slot;
        }
    }
    return std::nullopt;
}

std::optional<InventorySlot> largeSlot(PlayerState const& state) {
    for (std::size_t i = 1; i < k_arm_slot; ++i) {
        auto const slot = static_cast<InventorySlot>(i);
        if (state.spawn.loadout.weapons[i] != WeaponType::k_none &&
            carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot) ==
                weapon::WeaponCategoryType::k_large) {
            return slot;
        }
    }
    return std::nullopt;
}

// The pistol for the light and the medium, the shotgun for the heavy (their default side arms).
InventorySlot reloadingGunSlot(PlayerState const& state) {
    std::optional<InventorySlot> slot = slotHolding(state, WeaponType::k_pistol);
    if (!slot) slot = slotHolding(state, WeaponType::k_shotgun);
    EXPECT_TRUE(slot.has_value());
    return slot.value_or(InventorySlot::k_weapon_1);
}

Vec3<Length> readyLeftShoulder(PlayerState const& state, WeaponAim const& aim) {
    return detail::readyArmPose(torsoSkeletonPose(state, aim.frame, BodyMotion{}), BodySide::k_left)
        .shoulder;
}

Length handOffset(suit::SuitType suit) {
    return MilliMeterF64{suitHand(suit).palm_half.up} + MilliMeterF64{k_speed_lance_shaft_radius};
}

void expectSamePoint(Vec3<Length> const& a, Vec3<Length> const& b, MilliMeterF64 tol = k_exact) {
    EXPECT_QUANTITY_NEAR(a.x, b.x, tol);
    EXPECT_QUANTITY_NEAR(a.y, b.y, tol);
    EXPECT_QUANTITY_NEAR(a.z, b.z, tol);
}

void expectSameDir(Vec3<double> const& a, Vec3<double> const& b, double tol = k_axis_tol) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}

void expectSameBox(WeaponBoxPose const& a, WeaponBoxPose const& b) {
    expectSamePoint(a.center, b.center);
    expectSamePoint(a.half_extents, b.half_extents);
    expectSameDir(a.forward, b.forward);
    expectSameDir(a.right, b.right);
    expectSameDir(a.up, b.up);
}

void expectSameArm(HumanArmPose const& a, HumanArmPose const& b) {
    expectSamePoint(a.shoulder, b.shoulder);
    expectSamePoint(a.elbow, b.elbow);
    expectSamePoint(a.wrist, b.wrist);
    expectSameDir(a.hand_forward, b.hand_forward);
    expectSameDir(a.hand_up, b.hand_up);
    EXPECT_EQ(a.hold, b.hold);
    EXPECT_EQ(a.grip, b.grip);
    EXPECT_DOUBLE_EQ(a.open_share, b.open_share);
}

void expectOrthonormal(SpeedLanceHand const& h) {
    EXPECT_NEAR(dot(h.forward, h.forward), 1.0, k_axis_tol);
    EXPECT_NEAR(dot(h.up, h.up), 1.0, k_axis_tol);
    EXPECT_NEAR(dot(h.forward, h.up), 0.0, k_axis_tol);
}

// The foot of `p` on the lance's line.
Vec3<Length> footOnAxis(SpeedLanceAxis const& axis, Vec3<Length> const& p) {
    return axis.butt + axis.direction * dot(axis.direction, p - axis.butt);
}

Length offAxis(SpeedLanceAxis const& axis, Vec3<Length> const& p) {
    return magnitude(p - footOnAxis(axis, p));
}

// Every out state the hands tests sweep: per suit, yaw 0 and 1 rad, pitch 0, +30, -30 degrees.
template <typename F>
void forEachOutLook(F&& f) {
    for (suit::SuitType suit : k_suits) {
        for (double yaw : {0.0, 1.0}) {
            for (double pitch : {0.0, 30.0, -30.0}) {
                SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit) << " yaw "
                                                  << yaw << " pitch " << pitch);
                PlayerState state = agent(suit);
                look(state, yaw, pitch);
                f(state);
            }
        }
    }
}

// --- speedLanceHands ---

TEST(SpeedLanceHands, AxesOrthonormalAndThumbsTowardTheTip) {
    forEachOutLook([](PlayerState const& state) {
        SpeedLanceHands const h =
            speedLanceHands(state, readyLeftShoulder(state, weaponAimOf(state)));
        Vec3<double> const d = speedLanceAxis(state).direction;
        expectOrthonormal(h.left);
        expectOrthonormal(h.right);
        expectSameDir(cross(h.left.forward, h.left.up), d);
        expectSameDir(-cross(h.right.forward, h.right.up), d);
    });
}

TEST(SpeedLanceHands, PalmsOnTheShaftBelowTheAxis) {
    forEachOutLook([](PlayerState const& state) {
        SpeedLanceHands const h =
            speedLanceHands(state, readyLeftShoulder(state, weaponAimOf(state)));
        SpeedLanceAxis const axis = speedLanceAxis(state);
        Length const offset = handOffset(state.spawn.suit_type);
        Vec3<double> const world_up{0.0, 0.0, 1.0};
        for (Vec3<Length> const& palm : {h.left.palm, h.right.palm}) {
            EXPECT_QUANTITY_NEAR(offAxis(axis, palm), offset, k_line_tol);
            EXPECT_LT(dot(palm - footOnAxis(axis, palm), world_up), 0.0 * mm);
        }
    });
}

TEST(SpeedLanceHands, RightHandIsTheGapAheadOfTheLeft) {
    static_assert(k_speed_lance_hand_gap > 0 * mm);
    forEachOutLook([](PlayerState const& state) {
        SpeedLanceHands const h =
            speedLanceHands(state, readyLeftShoulder(state, weaponAimOf(state)));
        Vec3<double> const d = speedLanceAxis(state).direction;
        EXPECT_QUANTITY_NEAR(dot(h.right.palm - h.left.palm, d),
                             MilliMeterF64{k_speed_lance_hand_gap}, k_line_tol);
    });
}

TEST(SpeedLanceHands, LeftGripIsAheadOfTheShouldersFoot) {
    forEachOutLook([](PlayerState const& state) {
        Vec3<Length> const shoulder = readyLeftShoulder(state, weaponAimOf(state));
        SpeedLanceHands const h = speedLanceHands(state, shoulder);
        SpeedLanceAxis const axis = speedLanceAxis(state);
        EXPECT_QUANTITY_NEAR(
            dot(footOnAxis(axis, h.left.palm) - footOnAxis(axis, shoulder), axis.direction),
            MilliMeterF64{k_speed_lance_left_grip_ahead}, k_line_tol);
    });
}

TEST(SpeedLanceHands, ShoulderAlongTheLanceSlidesTheHandsAcrossItDoesNot) {
    forEachOutLook([](PlayerState const& state) {
        Vec3<Length> const shoulder = readyLeftShoulder(state, weaponAimOf(state));
        Vec3<double> const d = speedLanceAxis(state).direction;
        SpeedLanceHands const base = speedLanceHands(state, shoulder);

        Vec3<Length> const along = d * (100.0 * mm);
        SpeedLanceHands const slid = speedLanceHands(state, shoulder + along);
        expectSamePoint(base.left.palm + along, slid.left.palm, k_line_tol);
        expectSamePoint(base.right.palm + along, slid.right.palm, k_line_tol);

        Vec3<double> const side = normalized(cross(d, Vec3<double>{0.0, 0.0, 1.0}));
        Vec3<double> const over = normalized(cross(side, d));
        for (Vec3<double> const& across : {side, over}) {
            SpeedLanceHands const moved = speedLanceHands(state, shoulder + across * (100.0 * mm));
            expectSamePoint(base.left.palm, moved.left.palm, k_line_tol);
            expectSamePoint(base.right.palm, moved.right.palm, k_line_tol);
        }
    });
}

TEST(SpeedLanceHands, TranslatingBodyAndShoulderTranslatesThePalms) {
    forEachOutLook([](PlayerState const& state) {
        Vec3<Length> const shoulder = readyLeftShoulder(state, weaponAimOf(state));
        PlayerState moved = state;
        moved.live.body.position =
            moved.live.body.position + Vec3<ExactLength>{1234 * mm, -567 * mm, 89 * mm};
        Vec3<Length> const delta{1234.0 * mm, -567.0 * mm, 89.0 * mm};
        SpeedLanceHands const a = speedLanceHands(state, shoulder);
        SpeedLanceHands const b = speedLanceHands(moved, shoulder + delta);
        expectSamePoint(a.left.palm + delta, b.left.palm, k_line_tol);
        expectSamePoint(a.right.palm + delta, b.right.palm, k_line_tol);
        expectSameDir(a.left.forward, b.left.forward);
        expectSameDir(a.left.up, b.left.up);
        expectSameDir(a.right.forward, b.right.forward);
        expectSameDir(a.right.up, b.right.up);
    });
}

TEST(SpeedLanceHands, NearVerticalStaysFiniteOrthonormalAndDoesNotFlip) {
    for (suit::SuitType suit : k_suits) {
        for (double yaw : {0.0, 1.0}) {
            SCOPED_TRACE(::testing::Message()
                         << "suit " << static_cast<int>(suit) << " yaw " << yaw);
            for (double pitch : {-89.9, 89.9}) {
                PlayerState state = agent(suit);
                look(state, yaw, pitch);
                SpeedLanceHands const h =
                    speedLanceHands(state, readyLeftShoulder(state, weaponAimOf(state)));
                for (SpeedLanceHand const& hand : {h.left, h.right}) {
                    EXPECT_TRUE(std::isfinite(hand.palm.x.numerical_value_in(mm)));
                    EXPECT_TRUE(std::isfinite(hand.palm.y.numerical_value_in(mm)));
                    EXPECT_TRUE(std::isfinite(hand.palm.z.numerical_value_in(mm)));
                    expectOrthonormal(hand);
                }
            }
            // From -89.9 degrees to the look's clamp (-90) with the same shoulder point.
            PlayerState steep = agent(suit);
            look(steep, yaw, -89.9);
            Vec3<Length> const shoulder = readyLeftShoulder(steep, weaponAimOf(steep));
            PlayerState clamped = agent(suit);
            look(clamped, yaw, -90.0);
            Length const moved = magnitude(speedLanceHands(clamped, shoulder).left.palm -
                                           speedLanceHands(steep, shoulder).left.palm);
            EXPECT_LT(moved, 5.0 * mm);
        }
    }
}

// --- humanArmPoses while out ---

// The out states the arm tests sweep: per suit, its side arm (the pistol, the heavy's shotgun)
// and its tube gun current, yaw 0 and 1 rad, pitch 0, +30, -30 degrees.
template <typename F>
void forEachOutHold(F&& f) {
    for (suit::SuitType suit : k_suits) {
        PlayerState const base = agent(suit);
        std::optional<InventorySlot> const tube = tubeSlot(base);
        ASSERT_TRUE(tube.has_value());
        for (InventorySlot slot : {reloadingGunSlot(base), *tube}) {
            for (double yaw : {0.0, 1.0}) {
                for (double pitch : {0.0, 30.0, -30.0}) {
                    SCOPED_TRACE(::testing::Message()
                                 << "suit " << static_cast<int>(suit) << " slot "
                                 << static_cast<int>(slot) << " yaw " << yaw << " pitch " << pitch);
                    PlayerState state = base;
                    setCurrent(state, slot);
                    look(state, yaw, pitch);
                    f(state);
                }
            }
        }
    }
}

TEST(HumanArmPosesLance, BothArmsHoldTheLance) {
    forEachOutHold([](PlayerState const& state) {
        HumanArmPoses const arms = humanArmPoses(state, weaponAimOf(state), k_now);
        EXPECT_EQ(arms.left.hold, HandHold::k_lance);
        EXPECT_EQ(arms.right.hold, HandHold::k_lance);
        EXPECT_EQ(arms.left.grip, HandGrip::k_fist);
        EXPECT_EQ(arms.right.grip, HandGrip::k_cradle);
        EXPECT_EQ(arms.left.open_share, 0.0);
        EXPECT_EQ(arms.right.open_share, 0.0);
    });
}

TEST(HumanArmPosesLance, PalmsOnTheirLanceTargetsWithTheSuitsSegments) {
    forEachOutHold([](PlayerState const& state) {
        WeaponAim const aim = weaponAimOf(state);
        HumanArmPoses const arms = humanArmPoses(state, aim, k_now);
        SpeedLanceHands const h = speedLanceHands(state, readyLeftShoulder(state, aim));
        suit::SuitType const suit = state.spawn.suit_type;
        expectSamePoint(palmCenter(suit, arms.left), h.left.palm, 1.0 * mm);
        expectSamePoint(palmCenter(suit, arms.right), h.right.palm, 1.0 * mm);
        BodyProportions const& p = suitGeometry(suit).body_proportions;
        for (HumanArmPose const* arm : {&arms.left, &arms.right}) {
            EXPECT_QUANTITY_NEAR(magnitude(arm->elbow - arm->shoulder),
                                 MilliMeterF64{p.upper_arm_length}, k_exact);
            EXPECT_QUANTITY_NEAR(magnitude(arm->wrist - arm->elbow),
                                 MilliMeterF64{p.forearm_length}, k_exact);
        }
    });
}

TEST(HumanArmPosesLance, HandsHoldTheStatesLanceNotTheAim) {
    forEachOutHold([](PlayerState const& state) {
        double const yaw = yawFromQuantum(state.live.look.view_yaw);
        double const pitch = pitchFromQuantum(state.live.look.view_pitch);
        Vec3<Length> const target2 =
            eyePoint(state) + aimDirFromYawPitch(yaw + rad(5.0), pitch) * (10'000.0 * mm);
        WeaponAim const aim2 = weaponAim(state, target2, aimDirFromViewAngles(state));
        HumanArmPoses const arms = humanArmPoses(state, aim2, k_now);
        suit::SuitType const suit = state.spawn.suit_type;
        SpeedLanceAxis const axis = speedLanceAxis(state);
        Length const bound = handOffset(suit) + 1.0 * mm;
        EXPECT_LE(offAxis(axis, palmCenter(suit, arms.left)), bound);
        EXPECT_LE(offAxis(axis, palmCenter(suit, arms.right)), bound);
        SpeedLanceHands const h = speedLanceHands(state, readyLeftShoulder(state, aim2));
        expectSamePoint(palmCenter(suit, arms.left), h.left.palm, 1.0 * mm);
        expectSamePoint(palmCenter(suit, arms.right), h.right.palm, 1.0 * mm);
    });
}

// A pistol mid-way through its magazine reload, the pistol current and settled.
PlayerState pistolReloading(suit::SuitType suit, bool out) {
    PlayerState state = agent(suit, out);
    std::optional<InventorySlot> const slot = slotHolding(state, WeaponType::k_pistol);
    EXPECT_TRUE(slot.has_value());
    setCurrent(state, *slot);
    state.live.slots.magazine_reload_remaining[static_cast<std::size_t>(*slot)] =
        magazineReload(WeaponType::k_pistol) / 2;
    return state;
}

TEST(HumanArmPosesLance, LanceOverridesAReload) {
    for (suit::SuitType suit : {suit::SuitType::k_light, suit::SuitType::k_medium}) {
        PlayerState const out = pistolReloading(suit, true);
        HumanArmPoses const arms = humanArmPoses(out, weaponAimOf(out), k_now);
        EXPECT_EQ(arms.left.hold, HandHold::k_lance);
        EXPECT_EQ(arms.right.hold, HandHold::k_lance);
        PlayerState const in = pistolReloading(suit, false);
        EXPECT_EQ(humanArmPoses(in, weaponAimOf(in), k_now).left.hold, HandHold::k_reload);
    }
}

TEST(HumanArmPosesLance, RetractedLanceArmsMatchTheBlade) {
    for (suit::SuitType suit : k_suits) {
        PlayerState const base = agent(suit, false);
        std::optional<InventorySlot> const tube = tubeSlot(base);
        ASSERT_TRUE(tube.has_value());
        for (InventorySlot slot : {reloadingGunSlot(base), *tube}) {
            PlayerState lance = base;
            setCurrent(lance, slot);
            PlayerState blade = lance;
            blade.spawn.loadout.weapons[k_melee_slot] = WeaponType::k_sword;
            HumanArmPoses const a = humanArmPoses(lance, weaponAimOf(lance), k_now);
            HumanArmPoses const b = humanArmPoses(blade, weaponAimOf(blade), k_now);
            expectSameArm(a.left, b.left);
            expectSameArm(a.right, b.right);
        }
    }
}

// --- reloadMotion ---

TEST(ReloadMotionLance, NoReloadAnimationWhileOut) {
    for (suit::SuitType suit : {suit::SuitType::k_light, suit::SuitType::k_medium}) {
        PlayerState const out = pistolReloading(suit, true);
        EXPECT_FALSE(reloadMotion(out, k_now).has_value());
        PlayerState const in = pistolReloading(suit, false);
        EXPECT_TRUE(reloadMotion(in, k_now).has_value());
    }
}

// --- weaponBoxPoses ---

TEST(WeaponBoxPosesLance, CurrentSidearmAndTubeGunsRestWhileOut) {
    for (suit::SuitType suit : k_suits) {
        PlayerState const base = agent(suit);
        std::optional<InventorySlot> const tube = tubeSlot(base);
        ASSERT_TRUE(tube.has_value());
        std::optional<InventorySlot> const side = sidearmSlot(base);
        for (std::optional<InventorySlot> slot : {side, tube}) {
            if (!slot) continue;
            for (bool mid_switch : {false, true}) {
                SCOPED_TRACE(::testing::Message()
                             << "suit " << static_cast<int>(suit) << " slot "
                             << static_cast<int>(*slot) << " mid " << mid_switch);
                PlayerState state = base;
                setCurrent(state, *slot);
                if (mid_switch) {
                    state.live.slots.switched_at =
                        k_now - slotSwitchDuration(suit, state.spawn.loadout.weapons, *slot) / 2;
                }
                WeaponAim const aim = weaponAimOf(state);
                auto const poses = weaponBoxPoses(state, aim, k_now);
                auto const i = static_cast<std::size_t>(*slot);
                ASSERT_TRUE(poses[i].has_value());
                expectSameBox(*poses[i], idleWeaponPose(state, aim, k_now, *slot));
                EXPECT_FALSE(poses[k_melee_slot].has_value());
                EXPECT_FALSE(poses[k_arm_slot].has_value());
            }
        }
    }
}

TEST(WeaponBoxPosesLance, HeavysCurrentLargeGunHangsWhileOut) {
    PlayerState state = agent(suit::SuitType::k_heavy);
    std::optional<InventorySlot> const large = largeSlot(state);
    ASSERT_TRUE(large.has_value());
    setCurrent(state, *large);
    WeaponAim const aim = weaponAimOf(state);
    auto const i = static_cast<std::size_t>(*large);
    auto const poses = weaponBoxPoses(state, aim, k_now);
    ASSERT_TRUE(poses[i].has_value());
    expectSameBox(
        *poses[i],
        armReadyPose(state, aim, -1.0, state.spawn.loadout.weapons[i], 0.0, BodyMotion{}).gun);
    EXPECT_FALSE(poses[k_melee_slot].has_value());
}

// --- sidearmHandShare ---

TEST(SidearmHandShareLance, ZeroWhileOutOneWhenRetracted) {
    for (suit::SuitType suit : {suit::SuitType::k_light, suit::SuitType::k_medium}) {
        PlayerState out = agent(suit);
        std::optional<InventorySlot> const side = sidearmSlot(out);
        ASSERT_TRUE(side.has_value());
        setCurrent(out, *side);
        EXPECT_EQ(sidearmHandShare(out, AgentPresentation{}, k_now), std::optional<double>{0.0});
        PlayerState in = out;
        in.live.melee.deployed = false;
        in.live.melee.cooldown_remaining = 0 * ns;
        EXPECT_EQ(sidearmHandShare(in, AgentPresentation{}, k_now), std::optional<double>{1.0});
    }
}

// --- largeArmPose ---

void expectSameJoints(LargeArmPose const& a, LargeArmPose const& b) {
    for (std::size_t j = 0; j < a.joint.size(); ++j) expectSamePoint(a.joint[j], b.joint[j]);
}

TEST(LargeArmPoseLance, HangsWhileOutDrawnWhenRetracted) {
    PlayerState out = agent(suit::SuitType::k_heavy);
    std::optional<InventorySlot> const large = largeSlot(out);
    std::optional<InventorySlot> const other = tubeSlot(out);
    ASSERT_TRUE(large && other);
    setCurrent(out, *large);
    PlayerState not_current = out;
    setCurrent(not_current, *other);
    std::optional<LargeArmPose> const a = largeArmPose(out, weaponAimOf(out), k_now);
    std::optional<LargeArmPose> const b =
        largeArmPose(not_current, weaponAimOf(not_current), k_now);
    ASSERT_TRUE(a && b);
    expectSameJoints(*a, *b);

    PlayerState in = out;
    in.live.melee.deployed = false;
    in.live.melee.cooldown_remaining = 0 * ns;
    WeaponAim const aim = weaponAimOf(in);
    std::optional<LargeArmPose> const drawn = largeArmPose(in, aim, k_now);
    ASSERT_TRUE(drawn.has_value());
    ArmReadyPose const ready =
        armReadyPose(in, aim, -1.0, in.spawn.loadout.weapons[static_cast<std::size_t>(*large)], 1.0,
                     BodyMotion{});
    for (std::size_t j = 0; j < ready.joint.size(); ++j)
        expectSamePoint(drawn->joint[j], ready.joint[j]);
}

// --- utility arm ---

TEST(UtilityArmLance, ArmGunHangsWhileOutDrawnWhenRetracted) {
    PlayerState out = agent(suit::SuitType::k_medium);
    out.spawn.loadout.weapons[k_arm_slot] = WeaponType::k_railgun;
    out.live.arm.item = ArmItem::k_weapon;
    setCurrent(out, InventorySlot::k_arm);
    EXPECT_EQ(detail::armSlotReadyProgress(out, AgentPresentation{}, k_now), 0.0);
    PlayerState other = out;
    setCurrent(other, InventorySlot::k_weapon_1);
    expectSameBox(armWeaponBoxPose(out, weaponAimOf(out), k_now),
                  armWeaponBoxPose(other, weaponAimOf(other), k_now));

    PlayerState in = out;
    in.live.melee.deployed = false;
    in.live.melee.cooldown_remaining = 0 * ns;
    EXPECT_EQ(detail::armSlotReadyProgress(in, AgentPresentation{}, k_now), 1.0);
    WeaponAim const aim = weaponAimOf(in);
    expectSameBox(armWeaponBoxPose(in, aim, k_now),
                  armReadyPose(in, aim, 1.0, WeaponType::k_railgun, 1.0, BodyMotion{}).gun);
}

}  // namespace
}  // namespace unbound
