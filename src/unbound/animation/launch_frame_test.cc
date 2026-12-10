/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// WeaponAim::launch_frame (kinematics/weapon_pose.hpp): holdAimFrame's choice per hold class, the
// held poses that read the aim only through it (firingWeaponPose, muzzlePoint), withLaunchFrame,
// and armReadyPose's large side following the large frame while the body keeps facing the view.
// Never pins a hold-row value or a tilt size.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)
using Category = weapon::WeaponCategoryType;
using weapon::WeaponType;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr std::array<InventorySlot, 6> k_slots = {
    InventorySlot::k_melee,    InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
    InventorySlot::k_weapon_3, InventorySlot::k_weapon_4, InventorySlot::k_arm};

double radians(double deg) { return deg * std::numbers::pi / 180.0; }

// A state of `suit` away from the origin, facing `yaw_rad` and looking at `pitch_deg`, with the
// suit's default loadout and the railgun in the arm slot.
PlayerState placed(suit::SuitType suit, double yaw_rad, double pitch_deg) {
    PlayerState s;
    s.spawn.suit_type = suit;
    s.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = WeaponType::k_railgun;
    s.live.arm.item = ArmItem::k_weapon;
    s.live.body.position = Vec3Point<ExactLength>{1300 * mm, -450 * mm, 200 * mm};
    s.live.look.view_yaw = yawToQuantum(yaw_rad);
    s.live.look.view_pitch = pitchToQuantum(radians(pitch_deg));
    return s;
}

// A heavy holding `w` on its large carrier (`placedOn`), that slot current; returns the slot.
InventorySlot onLargeCarrier(PlayerState& s, WeaponType w) {
    auto const [weapons, slot] = placedOn(suit::SuitType::k_heavy, w, Category::k_large);
    s.spawn.loadout.weapons = weapons;
    s.live.slots.current = static_cast<std::uint8_t>(slot);
    return slot;
}

WeaponAim aimOf(PlayerState const& s, double yaw_rad, double pitch_deg) {
    Vec3<double> const dir = aimDirFromYawPitch(yaw_rad, radians(pitch_deg));
    return WeaponAim{dir, eyePoint(s) + dir * (10'000.0 * mm)};
}

WeaponAim withLarge(WeaponAim aim, Vec3<double> const& large) {
    aim.launch_frame = large;
    return aim;
}

bool fires(WeaponType w) {
    return w != WeaponType::k_none && weapon::category(w) != Category::k_melee;
}

void expectSameBits(Vec3<double> const& a, Vec3<double> const& b, std::string const& what) {
    EXPECT_EQ(a.x, b.x) << what;
    EXPECT_EQ(a.y, b.y) << what;
    EXPECT_EQ(a.z, b.z) << what;
}

void expectSameBits(Vec3<Length> const& a, Vec3<Length> const& b, std::string const& what) {
    EXPECT_QUANTITY_EQ(a.x, b.x) << what;
    EXPECT_QUANTITY_EQ(a.y, b.y) << what;
    EXPECT_QUANTITY_EQ(a.z, b.z) << what;
}

void expectSameBits(WeaponBoxPose const& a, WeaponBoxPose const& b, std::string const& what) {
    expectSameBits(a.center, b.center, what + " center");
    expectSameBits(a.forward, b.forward, what + " forward");
    expectSameBits(a.right, b.right, what + " right");
    expectSameBits(a.up, b.up, what + " up");
    expectSameBits(a.half_extents, b.half_extents, what + " half extents");
}

void expectSameBits(ArmReadyPose const& a, ArmReadyPose const& b, std::string const& what) {
    expectSameBits(a.gun, b.gun, what + " gun");
    for (std::size_t j = 0; j < 3; ++j) {
        expectSameBits(a.joint[j], b.joint[j], what + " joint " + std::to_string(j));
    }
    EXPECT_QUANTITY_EQ(a.slide, b.slide) << what;
    expectSameBits(a.hint, b.hint, what + " hint");
}

std::string label(suit::SuitType suit, InventorySlot slot) {
    return std::string(suit::name(suit)) + " slot " + std::to_string(static_cast<int>(slot));
}

// --- holdAimFrame ---

TEST(HoldAimFrameTest, WithoutALargeFrameEveryClassIsTheAimFrame) {
    WeaponAim const aim{aimDirFromYawPitch(0.3, 0.2), Vec3<Length>{}};
    for (std::size_t c = 0; c < k_hold_class_count; ++c) {
        expectSameBits(holdAimFrame(aim, static_cast<HoldClass>(c)), aim.frame,
                       "class " + std::to_string(c));
    }
}

TEST(HoldAimFrameTest, ALaunchFrameIsReadByTheLargeAndArmClassesAlone) {
    Vec3<double> const f2 = aimDirFromYawPitch(0.3, 0.6);
    WeaponAim const aim = withLarge(WeaponAim{aimDirFromYawPitch(0.3, 0.2), Vec3<Length>{}}, f2);
    for (std::size_t c = 0; c < k_hold_class_count; ++c) {
        auto const cls = static_cast<HoldClass>(c);
        expectSameBits(holdAimFrame(aim, cls),
                       cls == HoldClass::k_large || cls == HoldClass::k_arm ? f2 : aim.frame,
                       "class " + std::to_string(c));
    }
}

// --- firingWeaponPose / muzzlePoint ---

TEST(LargeFramePoseTest, ALargeFrameEqualToTheFrameChangesNoPoseOrMuzzle) {
    for (suit::SuitType const suit : k_suits) {
        for (double const pitch : {-60.0, 0.0, 30.0}) {
            PlayerState s = placed(suit, 1.1, pitch);
            WeaponAim const plain = aimOf(s, 1.1, pitch);
            WeaponAim const same = withLarge(plain, plain.frame);
            for (InventorySlot const slot : k_slots) {
                WeaponType const w = s.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
                if (!fires(w)) continue;
                std::string const what = label(suit, slot);
                expectSameBits(firingWeaponPose(s, same, slot), firingWeaponPose(s, plain, slot),
                               what);
                s.live.slots.current = static_cast<std::uint8_t>(slot);
                expectSameBits(muzzlePoint(s, same, 1), muzzlePoint(s, plain, 1), what);
            }
        }
    }
}

// Every slot of every suit: the large carrier's slot and the arm slot are posed in the launch
// frame, every other slot (hand-held carriers) in the aim frame.
TEST(LargeFramePoseTest, OnlyTheLargeCarriersSlotAndTheArmSlotFollowADifferentLaunchFrame) {
    int large_slots = 0;
    int other_slots = 0;
    for (suit::SuitType const suit : k_suits) {
        double const yaw = -0.8;
        PlayerState s = placed(suit, yaw, 5.0);
        WeaponAim const f1 = aimOf(s, yaw, 5.0);
        Vec3<double> const large = aimDirFromYawPitch(yaw, radians(25.0));
        WeaponAim const tilted = withLarge(f1, large);
        WeaponAim const f2{large, f1.target};
        for (InventorySlot const slot : k_slots) {
            WeaponType const w = s.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
            if (!fires(w)) continue;
            HoldClass const cls = holdClassForSlot(suit, slot, s.spawn.loadout.weapons);
            bool const is_large = cls == HoldClass::k_large || cls == HoldClass::k_arm;
            (is_large ? large_slots : other_slots) += 1;
            WeaponAim const& want = is_large ? f2 : f1;
            std::string const what = label(suit, slot);
            expectSameBits(firingWeaponPose(s, tilted, slot), firingWeaponPose(s, want, slot),
                           what);
            s.live.slots.current = static_cast<std::uint8_t>(slot);
            expectSameBits(muzzlePoint(s, tilted, 0), muzzlePoint(s, want, 0), what);
        }
    }
    EXPECT_GT(large_slots, 0);
    EXPECT_GT(other_slots, 0);
}

// The large carrier built by placedOn, its own large gun and a medium gun riding it: posed as for
// the large frame, and that pose really differs from the aim frame's (the case is not vacuous).
TEST(LargeFramePoseTest, AGunOnTheHeavysLargeCarrierIsPosedInTheLargeFrame) {
    for (WeaponType const w : {WeaponType::k_mortar, WeaponType::k_chaingun_m}) {
        double const yaw = 0.4;
        PlayerState s = placed(suit::SuitType::k_heavy, yaw, 0.0);
        InventorySlot const slot = onLargeCarrier(s, w);
        ASSERT_EQ(holdClassForSlot(suit::SuitType::k_heavy, slot, s.spawn.loadout.weapons),
                  HoldClass::k_large);
        WeaponAim const f1 = aimOf(s, yaw, 0.0);
        Vec3<double> const large = aimDirFromYawPitch(yaw, radians(30.0));
        WeaponAim const tilted = withLarge(f1, large);
        WeaponAim const f2{large, f1.target};
        std::string const what{weapon::name(w)};
        expectSameBits(heldWeaponPose(s, tilted), heldWeaponPose(s, f2), what);
        expectSameBits(muzzlePoint(s, tilted, 0), muzzlePoint(s, f2, 0), what);
        EXPECT_GT(magnitude(muzzlePoint(s, tilted, 0) - muzzlePoint(s, f1, 0)), 1.0 * mm) << what;
    }
}

// --- withLaunchFrame ---

TEST(WithLaunchFrameTest, KeepsFrameAndTargetAndSetsAUnitLargeFrame) {
    PlayerState const s = placed(suit::SuitType::k_heavy, 0.5, -20.0);
    WeaponAim const aim = aimOf(s, 0.5, -20.0);
    Vec3<Length> const point = eyePoint(s) + Vec3<double>{3.0, -1.0, -2.0} * (4'000.0 * mm);
    WeaponAim const got = withLaunchFrame(aim, s, point);
    expectSameBits(got.frame, aim.frame, "frame");
    expectSameBits(got.target, aim.target, "target");
    ASSERT_TRUE(got.launch_frame.has_value());
    EXPECT_NEAR(magnitude(*got.launch_frame), 1.0, 1e-12);
}

TEST(WithLaunchFrameTest, APointOnTheViewRayGivesTheViewAimsFrame) {
    for (suit::SuitType const suit : k_suits) {
        for (double const pitch : {-75.0, -45.0, -10.0, 0.0, 20.0, 60.0, 75.0}) {
            for (double const distance_mm : {1'000.0, 30'000.0, 400'000.0}) {
                double const yaw = 2.2;
                PlayerState const s = placed(suit, yaw, pitch);
                Vec3<Length> const point =
                    eyePoint(s) + aimDirFromViewAngles(s) * (distance_mm * mm);
                WeaponAim const aim = weaponAimOf(s);
                WeaponAim const got = withLaunchFrame(aim, s, point);
                ASSERT_TRUE(got.launch_frame.has_value());
                double const angle =
                    std::acos(std::clamp(dot(*got.launch_frame, aim.frame), -1.0, 1.0));
                EXPECT_LT(angle, 2e-3)
                    << suit::name(suit) << " pitch " << pitch << " distance " << distance_mm;
            }
        }
    }
}

TEST(WithLaunchFrameTest, TranslatingBodyAndPointTogetherKeepsTheLargeFrame) {
    for (double const pitch : {-80.0, -30.0, 0.0, 50.0}) {
        PlayerState const s = placed(suit::SuitType::k_heavy, -1.3, pitch);
        PlayerState moved = s;
        Vec3<Length> const shift{12'345.0 * mm, -6'789.0 * mm, 2'500.0 * mm};
        moved.live.body.position.x += 12'345 * mm;
        moved.live.body.position.y += -6'789 * mm;
        moved.live.body.position.z += 2'500 * mm;
        moved.live.body.prev_position = moved.live.body.position;
        Vec3<Length> const point = eyePoint(s) + Vec3<double>{0.6, 0.0, -0.8} * (25'000.0 * mm);
        WeaponAim const aim = aimOf(s, -1.3, pitch);
        WeaponAim const a = withLaunchFrame(aim, s, point);
        WeaponAim const b = withLaunchFrame(aim, moved, point + shift);
        ASSERT_TRUE(a.launch_frame.has_value());
        ASSERT_TRUE(b.launch_frame.has_value());
        EXPECT_LT(magnitude(*a.launch_frame - *b.launch_frame), 1e-9) << "pitch " << pitch;
    }
}

TEST(WithLaunchFrameTest, APointAtTheEyeGivesTheViewDirection) {
    PlayerState const s = placed(suit::SuitType::k_heavy, 0.9, -35.0);
    for (Vec3<double> const& off :
         {Vec3<double>{0.0, 0.0, 0.0}, Vec3<double>{0.0, 0.0, 1.0}, Vec3<double>{0.6, -0.8, 0.0}}) {
        Vec3<Length> const point = eyePoint(s) + off * (k_degenerate_aim_from_spawn_mm * 0.5);
        WeaponAim const got = withLaunchFrame(aimOf(s, 0.9, -35.0), s, point);
        ASSERT_TRUE(got.launch_frame.has_value());
        expectSameBits(*got.launch_frame, aimDirFromViewAngles(s), "degenerate");
    }
}

// --- armReadyPose ---

TEST(ArmReadyLargeFrameTest, TheDrawnLargeGunFollowsTheLargeFrameAndTheRootStays) {
    for (WeaponType const w : {WeaponType::k_chaingun_l, WeaponType::k_chaingun_m}) {
        double const yaw = 1.7;
        PlayerState s = placed(suit::SuitType::k_heavy, yaw, 10.0);
        InventorySlot const slot = onLargeCarrier(s, w);
        WeaponAim const plain = aimOf(s, yaw, 10.0);
        WeaponAim const tilted = withLarge(plain, aimDirFromYawPitch(yaw, radians(32.0)));
        std::string const what{weapon::name(w)};
        ArmReadyPose const got = armReadyPose(s, tilted, -1.0, w, 1.0);
        expectSameBits(got.gun, firingWeaponPose(s, tilted, slot), what);
        expectSameBits(got.joint[0], armReadyPose(s, plain, -1.0, w, 1.0).joint[0], what);
    }
}

TEST(ArmReadyLargeFrameTest, TheArmSlotSideFollowsTheLaunchFrame) {
    for (suit::SuitType const suit : k_suits) {
        double const yaw = -2.0;
        PlayerState s = placed(suit, yaw, 15.0);
        s.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        WeaponAim const plain = aimOf(s, yaw, 15.0);
        WeaponAim const tilted = withLarge(plain, aimDirFromYawPitch(yaw, radians(40.0)));
        for (double const tau : {0.5, 1.0}) {
            std::string const what = std::string(suit::name(suit)) + " tau " + std::to_string(tau);
            ArmReadyPose const got = armReadyPose(s, tilted, 1.0, WeaponType::k_railgun, tau);
            ArmReadyPose const base = armReadyPose(s, plain, 1.0, WeaponType::k_railgun, tau);
            expectSameBits(got.joint[0], base.joint[0], what);
            if (tau >= 1.0) {
                expectSameBits(got.gun, firingWeaponPose(s, tilted, InventorySlot::k_arm), what);
            }
        }
        expectSameBits(armReadyPose(s, tilted, 1.0, WeaponType::k_railgun, 0.0),
                       armReadyPose(s, plain, 1.0, WeaponType::k_railgun, 0.0), "tau 0");
    }
}

TEST(ArmReadyLargeFrameTest, ALargeFrameEqualToTheFrameChangesNeitherSide) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<double> sides{1.0};
        if (suit::describe(suit).capacity.large > 0) sides.push_back(-1.0);
        for (double const side : sides) {
            double const yaw = 0.3;
            PlayerState s = placed(suit, yaw, -25.0);
            WeaponType w = WeaponType::k_railgun;
            if (side < 0.0) {
                w = WeaponType::k_chaingun_l;
                (void)onLargeCarrier(s, w);
            }
            WeaponAim const plain = aimOf(s, yaw, -25.0);
            for (double const tau : {0.0, 0.4, 1.0}) {
                expectSameBits(armReadyPose(s, withLarge(plain, plain.frame), side, w, tau),
                               armReadyPose(s, plain, side, w, tau),
                               std::string(suit::name(suit)) + " side " + std::to_string(side) +
                                   " tau " + std::to_string(tau));
            }
        }
    }
}

TEST(HoldAimFrameTest, ALaunchFrameEqualToTheFrameGivesTheFrameForEveryClass) {
    WeaponAim const plain{aimDirFromYawPitch(-0.7, 0.4), Vec3<Length>{}};
    WeaponAim const same = withLarge(plain, plain.frame);
    for (std::size_t c = 0; c < k_hold_class_count; ++c) {
        expectSameBits(holdAimFrame(same, static_cast<HoldClass>(c)), plain.frame,
                       "class " + std::to_string(c));
    }
}

// The arm slot follows by hold class, not by weapon: a small non-railgun gun and the railgun both
// take the launch frame, and the pose really moves (the case is not vacuous).
TEST(LargeFramePoseTest, TheArmSlotFollowsTheLaunchFrameForASmallGunAndTheRailgun) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : {WeaponType::k_chaingun_s, WeaponType::k_railgun}) {
            double const yaw = 0.6;
            PlayerState s = placed(suit, yaw, 0.0);
            s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = w;
            s.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
            ASSERT_EQ(holdClassForSlot(suit, InventorySlot::k_arm, s.spawn.loadout.weapons),
                      HoldClass::k_arm);
            WeaponAim const f1 = aimOf(s, yaw, 0.0);
            Vec3<double> const launch = aimDirFromYawPitch(yaw, radians(30.0));
            WeaponAim const tilted = withLarge(f1, launch);
            WeaponAim const f2{launch, f1.target};
            std::string const what =
                label(suit, InventorySlot::k_arm) + " " + std::string(weapon::name(w));
            expectSameBits(firingWeaponPose(s, tilted, InventorySlot::k_arm),
                           firingWeaponPose(s, f2, InventorySlot::k_arm), what);
            expectSameBits(muzzlePoint(s, tilted, 0), muzzlePoint(s, f2, 0), what);
            EXPECT_GT(magnitude(muzzlePoint(s, tilted, 0) - muzzlePoint(s, f1, 0)), 1.0 * mm)
                << what;
        }
    }
}

TEST(ArmReadyLargeFrameTest, TheGrappleIgnoresTheLaunchFrame) {
    for (suit::SuitType const suit : k_suits) {
        double const yaw = 1.2;
        PlayerState s = placed(suit, yaw, 20.0);
        s.live.arm.item = ArmItem::k_grapple;
        WeaponAim const plain = aimOf(s, yaw, 20.0);
        WeaponAim const tilted = withLarge(plain, aimDirFromYawPitch(yaw, radians(45.0)));
        for (double const tau : {0.0, 0.5, 1.0}) {
            expectSameBits(armReadyPose(s, tilted, 1.0, WeaponType::k_grapple, tau),
                           armReadyPose(s, plain, 1.0, WeaponType::k_grapple, tau),
                           std::string(suit::name(suit)) + " tau " + std::to_string(tau));
        }
    }
}

}  // namespace
}  // namespace unbound
