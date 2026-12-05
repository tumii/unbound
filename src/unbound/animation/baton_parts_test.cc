/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/baton_parts.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <optional>

#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using weapon::WeaponCategoryType;
using weapon::WeaponType;

inline constexpr MilliMeterF64 k_tol = 1e-6 * mm;

Length folded() { return MilliMeterF64{k_melee_folded_length}; }
Length headLength() { return MilliMeterF64{k_shock_baton_head_length}; }

// A box of length `length` along `forward`, centred at `center`, with a 15 x 10 mm section.
WeaponBoxPose boxOf(Length length, Vec3<double> forward = {1.0, 0.0, 0.0},
                    Vec3<double> right = {0.0, -1.0, 0.0},
                    Vec3<Length> center = {100.0 * mm, -50.0 * mm, 1200.0 * mm}) {
    return WeaponBoxPose{center, forward, right, cross(right, forward),
                         Vec3<Length>{15.0 * mm, 10.0 * mm, length * 0.5}};
}

// A box whose axes are not world-aligned.
WeaponBoxPose rotatedBoxOf(Length length) {
    Vec3<double> const forward = normalized(Vec3<double>{0.6, 0.48, 0.64});
    Vec3<double> const right = normalized(cross(forward, Vec3<double>{0.0, 0.0, 1.0}));
    return boxOf(length, forward, right, Vec3<Length>{-300.0 * mm, 700.0 * mm, 900.0 * mm});
}

Vec3<Length> rearFace(WeaponBoxPose const& p) { return p.center - p.forward * p.half_extents.z; }
Vec3<Length> frontFace(WeaponBoxPose const& p) { return p.center + p.forward * p.half_extents.z; }

void expectPointNear(Vec3<Length> const& a, Vec3<Length> const& b, Length tol) {
    EXPECT_QUANTITY_NEAR(a.x, b.x, tol);
    EXPECT_QUANTITY_NEAR(a.y, b.y, tol);
    EXPECT_QUANTITY_NEAR(a.z, b.z, tol);
}

void expectDirEq(Vec3<double> const& a, Vec3<double> const& b) {
    EXPECT_NEAR(a.x, b.x, 1e-12);
    EXPECT_NEAR(a.y, b.y, 1e-12);
    EXPECT_NEAR(a.z, b.z, 1e-12);
}

void expectPartEq(WeaponPartPose const& a, WeaponPartPose const& b) {
    EXPECT_EQ(a.shape, b.shape);
    expectPointNear(a.pose.center, b.pose.center, k_tol);
    expectDirEq(a.pose.forward, b.pose.forward);
    expectDirEq(a.pose.right, b.pose.right);
    expectDirEq(a.pose.up, b.pose.up);
    expectPointNear(a.pose.half_extents, b.pose.half_extents, k_tol);
    EXPECT_QUANTITY_NEAR(a.corner_radius, b.corner_radius, k_tol);
}

void expectSameParts(WeaponPartPoses const& a, WeaponPartPoses const& b) {
    ASSERT_EQ(a.count, b.count);
    for (std::size_t i = 0; i < a.count; ++i) {
        SCOPED_TRACE(i);
        expectPartEq(a.parts[i], b.parts[i]);
    }
}

// Every relation a two-part baton result must hold against its box; returns the head length.
Length expectRodAndHead(WeaponPartPoses const& r, WeaponBoxPose const& box) {
    EXPECT_EQ(r.count, 2u);
    if (r.count != 2) return 0.0 * mm;
    WeaponPartPose const& rod = r.parts[0];
    WeaponPartPose const& head = r.parts[1];
    for (WeaponPartPose const* part : {&rod, &head}) {
        EXPECT_EQ(part->shape, WeaponPartShape::k_cylinder);
        EXPECT_QUANTITY_EQ(part->pose.half_extents.x, part->pose.half_extents.y);
        expectDirEq(part->pose.forward, box.forward);
        expectDirEq(part->pose.right, box.right);
        expectDirEq(part->pose.up, box.up);
        EXPECT_QUANTITY_NEAR(part->corner_radius, 0.0 * mm, k_tol);
    }
    expectPointNear(rearFace(rod.pose), rearFace(box), k_tol);
    expectPointNear(frontFace(head.pose), frontFace(box), k_tol);
    expectPointNear(frontFace(rod.pose), rearFace(head.pose), k_tol);
    EXPECT_GT(head.pose.half_extents.x, rod.pose.half_extents.x);
    EXPECT_QUANTITY_NEAR(rod.pose.half_extents.x, MilliMeterF64{k_shock_baton_rod_radius}, k_tol);
    EXPECT_QUANTITY_NEAR(head.pose.half_extents.x, MilliMeterF64{k_shock_baton_head_radius}, k_tol);
    return head.pose.half_extents.z * 2.0;
}

WeaponPartPoses baton(WeaponBoxPose const& box) {
    return drawnWeaponParts(box, WeaponType::k_shock_baton, 0.0, 0.0, 0.0,
                            WeaponCategoryType::k_melee);
}

// --- class (a): every other type is weaponPartPoses ---

TEST(DrawnWeaponPartsTest, NonBatonTypesAreExactlyWeaponPartPoses) {
    WeaponBoxPose const long_box = boxOf(folded() + 600.0 * mm);
    for (WeaponType const type : {WeaponType::k_sword, WeaponType::k_speed_lance}) {
        SCOPED_TRACE(static_cast<int>(type));
        expectSameParts(
            drawnWeaponParts(long_box, type, 0.3, 0.0, 0.0, WeaponCategoryType::k_melee),
            weaponPartPoses(long_box, type, 0.3, 0.0, 0.0, WeaponCategoryType::k_melee));
    }
    WeaponBoxPose const gun_box = rotatedBoxOf(400.0 * mm);
    for (WeaponCategoryType const carrier :
         {WeaponCategoryType::k_side_arm, WeaponCategoryType::k_arm}) {
        expectSameParts(drawnWeaponParts(gun_box, WeaponType::k_pistol, 0.7, 0.4, 0.2, carrier),
                        weaponPartPoses(gun_box, WeaponType::k_pistol, 0.7, 0.4, 0.2, carrier));
    }
    expectSameParts(drawnWeaponParts(gun_box, WeaponType::k_shotgun, 0.0, 0.0, 0.3,
                                     WeaponCategoryType::k_small),
                    weaponPartPoses(gun_box, WeaponType::k_shotgun, 0.0, 0.0, 0.3,
                                    WeaponCategoryType::k_small));
}

// --- class (b): the baton at grip length falls through ---

TEST(DrawnWeaponPartsTest, BatonAtGripLengthIsWeaponPartPoses) {
    for (WeaponBoxPose const& box : {boxOf(folded()), rotatedBoxOf(folded())}) {
        expectSameParts(baton(box), weaponPartPoses(box, WeaponType::k_shock_baton, 0.0, 0.0, 0.0,
                                                    WeaponCategoryType::k_melee));
    }
}

TEST(DrawnWeaponPartsTest, BatonHalfAMillimetreOverGripLengthStillFallsThrough) {
    WeaponBoxPose const box = boxOf(folded() + 0.5 * mm);
    expectSameParts(baton(box), weaponPartPoses(box, WeaponType::k_shock_baton, 0.0, 0.0, 0.0,
                                                WeaponCategoryType::k_melee));
}

// --- classes (c) and (d): the rod and the head ---

TEST(DrawnWeaponPartsTest, BatonOneAndAHalfMillimetresOverGripLengthIsRodAndHead) {
    WeaponBoxPose const box = boxOf(folded() + 1.5 * mm);
    Length const h = expectRodAndHead(baton(box), box);
    EXPECT_QUANTITY_NEAR(h, 1.5 * mm, k_tol);
}

TEST(DrawnWeaponPartsTest, ShortSwingKeepsTheRodAtGripLengthAndGrowsTheHead) {
    for (Length const extra : std::initializer_list<Length>{Length{2.0 * mm}, headLength() * 0.5,
                                                            headLength() - 1.0 * mm}) {
        WeaponBoxPose const box = boxOf(folded() + extra);
        WeaponPartPoses const r = baton(box);
        Length const h = expectRodAndHead(r, box);
        EXPECT_QUANTITY_NEAR(h, extra, k_tol);
        ASSERT_EQ(r.count, 2u);
        EXPECT_QUANTITY_NEAR(r.parts[0].pose.half_extents.z * 2.0, folded(), k_tol);
    }
}

TEST(DrawnWeaponPartsTest, LongSwingCapsTheHeadAndGrowsTheRod) {
    for (Length const extra : std::initializer_list<Length>{headLength(), headLength() + 1.0 * mm,
                                                            headLength() + 900.0 * mm}) {
        WeaponBoxPose const box = boxOf(folded() + extra);
        WeaponPartPoses const r = baton(box);
        Length const h = expectRodAndHead(r, box);
        EXPECT_QUANTITY_NEAR(h, headLength(), k_tol);
        ASSERT_EQ(r.count, 2u);
        EXPECT_QUANTITY_NEAR(r.parts[0].pose.half_extents.z * 2.0, folded() + extra - headLength(),
                             k_tol);
    }
}

TEST(DrawnWeaponPartsTest, HeadLengthIsContinuousAcrossTheCap) {
    Length const below = expectRodAndHead(baton(boxOf(folded() + headLength() - 1.0 * mm)),
                                          boxOf(folded() + headLength() - 1.0 * mm));
    Length const at =
        expectRodAndHead(baton(boxOf(folded() + headLength())), boxOf(folded() + headLength()));
    Length const above = expectRodAndHead(baton(boxOf(folded() + headLength() + 1.0 * mm)),
                                          boxOf(folded() + headLength() + 1.0 * mm));
    EXPECT_QUANTITY_NEAR(below, headLength() - 1.0 * mm, k_tol);
    EXPECT_QUANTITY_NEAR(at, headLength(), k_tol);
    EXPECT_QUANTITY_NEAR(above, headLength(), k_tol);
}

TEST(DrawnWeaponPartsTest, RotatedBoxGivesTheSameRelationsInItsOwnFrame) {
    for (Length const extra :
         std::initializer_list<Length>{Length{40.0 * mm}, headLength() + 500.0 * mm}) {
        WeaponBoxPose const box = rotatedBoxOf(folded() + extra);
        Length const h = expectRodAndHead(baton(box), box);
        EXPECT_QUANTITY_NEAR(h, extra < headLength() ? extra : headLength(), k_tol);
    }
}

TEST(DrawnWeaponPartsTest, TwoPartResultIgnoresSpinFoldBreakAndCarrier) {
    WeaponBoxPose const box = rotatedBoxOf(folded() + 450.0 * mm);
    WeaponPartPoses const reference = baton(box);
    for (WeaponCategoryType const carrier :
         {WeaponCategoryType::k_melee, WeaponCategoryType::k_side_arm, WeaponCategoryType::k_arm,
          WeaponCategoryType::k_none}) {
        expectSameParts(drawnWeaponParts(box, WeaponType::k_shock_baton, 1.3, 0.8, 0.5, carrier),
                        reference);
    }
}

// --- smoke: a committed baton swing through weaponBoxPoses ---

PlayerState swingingState(suit::SuitType suit, WeaponType melee) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = melee;
    state.live.melee.swing_yaw = yawToQuantum(0.4);
    state.live.melee.swing_pitch = pitchToQuantum(0.1);
    // Just past the middle of the swing: well past the grab and the blade's extension.
    state.live.melee.cooldown_remaining = meleeCooldown(melee) - meleeOf(melee).swing / 20 * 11;
    return state;
}

TEST(DrawnWeaponPartsSmokeTest, MidSwingBatonHeadEndsAtTheMeleeRangeAndTheSwordStaysOneBox) {
    constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
    auto const melee_index = static_cast<std::size_t>(InventorySlot::k_melee);
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(static_cast<int>(suit));
        PlayerState const state = swingingState(suit, WeaponType::k_shock_baton);
        ASSERT_TRUE(meleeSwingProgress(state).has_value());
        Vec3<double> const dir{1.0, 0.0, 0.0};
        WeaponAim const aim{dir, eyePoint(state) + dir * k_view_aim_distance_mm};
        std::optional<WeaponBoxPose> const box = weaponBoxPoses(state, aim, k_now)[melee_index];
        ASSERT_TRUE(box.has_value());
        WeaponCategoryType const carrier =
            carrierClass(suit, state.spawn.loadout.weapons, InventorySlot::k_melee);
        WeaponPartPoses const r =
            drawnWeaponParts(*box, WeaponType::k_shock_baton, 0.0, 0.0, 0.0, carrier);
        ASSERT_EQ(r.count, 2u);
        Vec3<Length> const pivot =
            eyePoint(state) - Vec3<Length>{0.0 * mm, 0.0 * mm, k_melee_pivot_below_eye_mm};
        EXPECT_QUANTITY_NEAR(magnitude(frontFace(r.parts[1].pose) - pivot),
                             Length{meleeOf(WeaponType::k_shock_baton).range}, 1.0 * mm);

        PlayerState const sword = swingingState(suit, WeaponType::k_sword);
        std::optional<WeaponBoxPose> const sword_box =
            weaponBoxPoses(sword, aim, k_now)[melee_index];
        ASSERT_TRUE(sword_box.has_value());
        WeaponPartPoses const s = drawnWeaponParts(
            *sword_box, WeaponType::k_sword, 0.0, 0.0, 0.0,
            carrierClass(suit, sword.spawn.loadout.weapons, InventorySlot::k_melee));
        EXPECT_EQ(s.count, 1u);
    }
}

}  // namespace
}  // namespace unbound
