/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/ego_context.hpp"

#include <gtest/gtest.h>

#include <optional>

#include "src/unbound/shell/session_datums.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::app {
namespace {

TEST(EgoContextFromTest, NoBodyEverythingIsDefaultAndNormalIsIgnored) {
    SessionView view;
    view.local.has_body = false;
    // Set fields that would prove they leaked through if has_body were
    // ignored -- the contract says "no ego to derive context from" makes
    // every field the default, nearest_face_normal included.
    view.local.state.live.body.grounded = true;
    view.local.state.live.body.jetting = true;
    view.local.state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    view.local.state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    view.local.state.spawn.suit_type = suit::SuitType::k_heavy;
    view.local.state.live.arm.item = ArmItem::k_grapple;

    EgoContext const ego = egoContextFrom(view, std::optional<Vec3d>{Vec3d{1.0, 0.0, 0.0}});

    EXPECT_FALSE(ego.has_body);
    EXPECT_FALSE(ego.grounded);
    EXPECT_FALSE(ego.attached);
    EXPECT_FALSE(ego.jetting);
    EXPECT_EQ(ego.current_slot, 0);
    EXPECT_EQ(ego.suit_type, suit::SuitType::k_light);
    EXPECT_EQ(ego.arm_item, ArmItem::k_grenade) << "the documented default, not the state's own";
    EXPECT_FALSE(ego.facing_face_normal.has_value());
}

TEST(EgoContextFromTest, SkiLockedIsAttached) {
    SessionView view;
    view.local.has_body = true;
    view.local.state.live.body.ski_locked = true;

    EgoContext const ego = egoContextFrom(view, std::nullopt);

    EXPECT_TRUE(ego.attached);
}

TEST(EgoContextFromTest, NeitherLatchIsNotAttached) {
    SessionView view;
    view.local.has_body = true;

    EgoContext const ego = egoContextFrom(view, std::nullopt);

    EXPECT_FALSE(ego.attached);
}

TEST(EgoContextFromTest, GroundedJettingWeaponsAndSuitComeFromTheState) {
    SessionView view;
    view.local.has_body = true;
    view.local.state.live.body.grounded = true;
    view.local.state.live.body.jetting = true;
    view.local.state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_mortar;
    view.local.state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    view.local.state.spawn.suit_type = suit::SuitType::k_medium;

    EgoContext const ego = egoContextFrom(view, std::nullopt);

    EXPECT_TRUE(ego.grounded);
    EXPECT_TRUE(ego.jetting);
    EXPECT_EQ(ego.current_slot, static_cast<std::uint8_t>(InventorySlot::k_weapon_4));
    EXPECT_EQ(ego.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_mortar);
    EXPECT_EQ(ego.suit_type, suit::SuitType::k_medium);
}

// EgoContext::arm_item is what lets KeyMapper::map's arm_is_weapon gate
// actually see a k_weapon/k_grapple arm -- it must come straight from view.state, not stay at the
// struct's own default.
TEST(EgoContextFromTest, ArmItemComesFromTheState) {
    SessionView view;
    view.local.has_body = true;
    view.local.state.live.arm.item = ArmItem::k_weapon;

    EgoContext const ego = egoContextFrom(view, std::nullopt);

    EXPECT_EQ(ego.arm_item, ArmItem::k_weapon);
}

TEST(EgoContextFromTest, MeleeDeployedMirrorsTheState) {
    for (bool deployed : {false, true}) {
        SessionView view;
        view.local.has_body = true;
        view.local.state.live.melee.deployed = deployed;
        EXPECT_EQ(egoContextFrom(view, std::nullopt).melee_deployed, deployed);
    }
}

TEST(EgoContextFromTest, MeleeDeployedIsFalseWithoutABody) {
    SessionView view;
    view.local.has_body = false;
    view.local.state.live.melee.deployed = true;
    EXPECT_FALSE(egoContextFrom(view, std::nullopt).melee_deployed);
}

TEST(EgoContextFromTest, GivenNormalPassesThroughUnchangedWhenThereIsABody) {
    SessionView view;
    view.local.has_body = true;
    Vec3d const normal{0.0, -1.0, 0.0};

    EgoContext const ego = egoContextFrom(view, std::optional<Vec3d>{normal});

    ASSERT_TRUE(ego.facing_face_normal.has_value());
    EXPECT_EQ(ego.facing_face_normal->x, normal.x);
    EXPECT_EQ(ego.facing_face_normal->y, normal.y);
    EXPECT_EQ(ego.facing_face_normal->z, normal.z);
}

TEST(EgoContextFromTest, NoNormalGivenWhenThereIsABodyStaysEmpty) {
    SessionView view;
    view.local.has_body = true;

    EgoContext const ego = egoContextFrom(view, std::nullopt);

    EXPECT_FALSE(ego.facing_face_normal.has_value());
}

}  // namespace
}  // namespace unbound::app
