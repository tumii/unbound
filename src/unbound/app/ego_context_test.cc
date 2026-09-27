#include "src/unbound/app/ego_context.hpp"

#include <gtest/gtest.h>

#include <optional>

#include "src/unbound/app/session_view.hpp"
#include "src/unbound/core/types.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/arm_item.hpp"

namespace unbound::app {
namespace {

TEST(EgoContextFromTest, NoBodyEverythingIsDefaultAndNormalIsIgnored) {
    SessionView view;
    view.local.has_body = false;
    // Set fields that would prove they leaked through if has_body were
    // ignored -- the contract says "no ego to derive context from" makes
    // every field the default, nearest_face_normal included.
    view.local.state.body.grounded = true;
    view.local.state.body.structure_supported = true;
    view.local.state.body.jetting = true;
    view.local.state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    view.local.state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    view.local.state.suit_type = suit::SuitType::k_heavy;
    view.local.state.arm.item = ArmItem::k_grapple;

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

TEST(EgoContextFromTest, StructureSupportedAloneIsAttached) {
    SessionView view;
    view.local.has_body = true;
    view.local.state.body.structure_supported = true;
    view.local.state.body.wall_supported = false;

    EgoContext const ego = egoContextFrom(view, std::nullopt);

    EXPECT_TRUE(ego.attached);
}

TEST(EgoContextFromTest, WallSupportedAloneIsAttached) {
    SessionView view;
    view.local.has_body = true;
    view.local.state.body.structure_supported = false;
    view.local.state.body.wall_supported = true;

    EgoContext const ego = egoContextFrom(view, std::nullopt);

    EXPECT_TRUE(ego.attached);
}

TEST(EgoContextFromTest, NeitherLatchIsNotAttached) {
    SessionView view;
    view.local.has_body = true;
    view.local.state.body.structure_supported = false;
    view.local.state.body.wall_supported = false;

    EgoContext const ego = egoContextFrom(view, std::nullopt);

    EXPECT_FALSE(ego.attached);
}

TEST(EgoContextFromTest, GroundedJettingWeaponsAndSuitComeFromTheState) {
    SessionView view;
    view.local.has_body = true;
    view.local.state.body.grounded = true;
    view.local.state.body.jetting = true;
    view.local.state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_mortar;
    view.local.state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    view.local.state.suit_type = suit::SuitType::k_medium;

    EgoContext const ego = egoContextFrom(view, std::nullopt);

    EXPECT_TRUE(ego.grounded);
    EXPECT_TRUE(ego.jetting);
    EXPECT_EQ(ego.current_slot, static_cast<std::uint8_t>(InventorySlot::k_weapon_4));
    EXPECT_EQ(ego.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_mortar);
    EXPECT_EQ(ego.suit_type, suit::SuitType::k_medium);
}

// PLAN-arm-alternatives: EgoContext::arm_item is what lets KeyMapper::map's arm_is_weapon gate
// actually see a k_weapon/k_grapple arm -- it must come straight from view.state, not stay at the
// struct's own default.
TEST(EgoContextFromTest, ArmItemComesFromTheState) {
    SessionView view;
    view.local.has_body = true;
    view.local.state.arm.item = ArmItem::k_weapon;

    EgoContext const ego = egoContextFrom(view, std::nullopt);

    EXPECT_EQ(ego.arm_item, ArmItem::k_weapon);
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
