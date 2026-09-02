#include "src/unbound/app/ego_context.hpp"

#include <gtest/gtest.h>

#include <optional>

#include "src/unbound/app/session.hpp"
#include "src/unbound/core/types.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon.hpp"

namespace unbound::app {
namespace {

TEST(EgoContextFromTest, NoBodyEverythingIsDefaultAndNormalIsIgnored) {
    LocalPlayerView view;
    view.has_body = false;
    // Set fields that would prove they leaked through if has_body were
    // ignored -- the contract says "no ego to derive context from" makes
    // every field the default, nearest_face_normal included.
    view.state.grounded = true;
    view.state.structure_supported = true;
    view.state.jetting = true;
    view.state.weapons[static_cast<std::size_t>(InventorySlot::k_small)] = WeaponType::k_chaingun_s;
    view.state.current_slot = static_cast<std::uint8_t>(InventorySlot::k_small);
    view.state.suit_type = SuitType::k_heavy;

    EgoContext const ego = egoContextFrom(view, std::optional<Vec3d>{Vec3d{1.0, 0.0, 0.0}});

    EXPECT_FALSE(ego.has_body);
    EXPECT_FALSE(ego.grounded);
    EXPECT_FALSE(ego.attached);
    EXPECT_FALSE(ego.jetting);
    EXPECT_EQ(ego.current_slot, 0);
    EXPECT_EQ(ego.suit_type, SuitType::k_light);
    EXPECT_FALSE(ego.facing_face_normal.has_value());
}

TEST(EgoContextFromTest, StructureSupportedAloneIsAttached) {
    LocalPlayerView view;
    view.has_body = true;
    view.state.structure_supported = true;
    view.state.wall_supported = false;

    EgoContext const ego = egoContextFrom(view, std::nullopt);

    EXPECT_TRUE(ego.attached);
}

TEST(EgoContextFromTest, WallSupportedAloneIsAttached) {
    LocalPlayerView view;
    view.has_body = true;
    view.state.structure_supported = false;
    view.state.wall_supported = true;

    EgoContext const ego = egoContextFrom(view, std::nullopt);

    EXPECT_TRUE(ego.attached);
}

TEST(EgoContextFromTest, NeitherLatchIsNotAttached) {
    LocalPlayerView view;
    view.has_body = true;
    view.state.structure_supported = false;
    view.state.wall_supported = false;

    EgoContext const ego = egoContextFrom(view, std::nullopt);

    EXPECT_FALSE(ego.attached);
}

TEST(EgoContextFromTest, GroundedJettingWeaponsAndSuitComeFromTheState) {
    LocalPlayerView view;
    view.has_body = true;
    view.state.grounded = true;
    view.state.jetting = true;
    view.state.weapons[static_cast<std::size_t>(InventorySlot::k_large)] = WeaponType::k_mortar;
    view.state.current_slot = static_cast<std::uint8_t>(InventorySlot::k_large);
    view.state.suit_type = SuitType::k_medium;

    EgoContext const ego = egoContextFrom(view, std::nullopt);

    EXPECT_TRUE(ego.grounded);
    EXPECT_TRUE(ego.jetting);
    EXPECT_EQ(ego.current_slot, static_cast<std::uint8_t>(InventorySlot::k_large));
    EXPECT_EQ(ego.weapons[static_cast<std::size_t>(InventorySlot::k_large)], WeaponType::k_mortar);
    EXPECT_EQ(ego.suit_type, SuitType::k_medium);
}

TEST(EgoContextFromTest, GivenNormalPassesThroughUnchangedWhenThereIsABody) {
    LocalPlayerView view;
    view.has_body = true;
    Vec3d const normal{0.0, -1.0, 0.0};

    EgoContext const ego = egoContextFrom(view, std::optional<Vec3d>{normal});

    ASSERT_TRUE(ego.facing_face_normal.has_value());
    EXPECT_EQ(ego.facing_face_normal->x, normal.x);
    EXPECT_EQ(ego.facing_face_normal->y, normal.y);
    EXPECT_EQ(ego.facing_face_normal->z, normal.z);
}

TEST(EgoContextFromTest, NoNormalGivenWhenThereIsABodyStaysEmpty) {
    LocalPlayerView view;
    view.has_body = true;

    EgoContext const ego = egoContextFrom(view, std::nullopt);

    EXPECT_FALSE(ego.facing_face_normal.has_value());
}

}  // namespace
}  // namespace unbound::app
