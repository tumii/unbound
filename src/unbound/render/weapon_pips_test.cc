#include "src/unbound/render/weapon_pips.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_table.hpp"

// weaponRowPipFills' own doc contract (PLAN-night4-weapon-pips-pistol-magazine): the pistol is the
// magazine exemplar (weaponSpec(k_pistol).magazine == k_weapon_row_max_pips exactly, so its whole
// magazine always draws as pips), the shotgun is the fixed two-pip exemplar, and a plain-cooldown
// weapon (chaingun S) is the empty-vector exemplar -- every count/duration read from weaponSpec,
// never a literal 12/100ms/1s.
namespace unbound::render {
namespace {

TEST(WeaponRowPipFillsTest, NonMagazineNonShotgunWeaponIsEmpty) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    state.weapons[slot_index] = WeaponType::k_chaingun_s;
    ASSERT_FALSE(hasMagazine(WeaponType::k_chaingun_s)) << "test setup";

    EXPECT_TRUE(weaponRowPipFills(state, InventorySlot::k_weapon_1).empty());
}

TEST(WeaponRowPipFillsTest, MeleeSlotIsEmpty) {
    PlayerState const state;  // slot 0 defaults to k_melee, which never has a magazine
    EXPECT_TRUE(weaponRowPipFills(state, InventorySlot::k_melee).empty());
}

TEST(WeaponRowPipFillsTest, FullMagazineNotReloadingHasEveryPipFilled) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    WeaponSpec const& spec = weaponSpec(WeaponType::k_pistol);
    state.weapons[slot_index] = WeaponType::k_pistol;
    state.magazine_rounds[slot_index] = spec.magazine;
    state.magazine_reload_remaining[slot_index] = 0 * ns;

    std::vector<float> const fills = weaponRowPipFills(state, InventorySlot::k_weapon_1);

    ASSERT_EQ(fills.size(), static_cast<std::size_t>(spec.magazine));
    for (float f : fills) EXPECT_FLOAT_EQ(f, 1.0f);
}

TEST(WeaponRowPipFillsTest, PartlySpentMagazineNotReloadingFillsExactlyTheRoundsCount) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    WeaponSpec const& spec = weaponSpec(WeaponType::k_pistol);
    auto const rounds = static_cast<std::uint8_t>(spec.magazine / 2);
    ASSERT_GT(rounds, 0) << "test setup: needs at least one loaded round";
    ASSERT_LT(rounds, spec.magazine) << "test setup: needs a genuinely partial magazine";
    state.weapons[slot_index] = WeaponType::k_pistol;
    state.magazine_rounds[slot_index] = rounds;
    state.magazine_reload_remaining[slot_index] = 0 * ns;

    std::vector<float> const fills = weaponRowPipFills(state, InventorySlot::k_weapon_1);

    ASSERT_EQ(fills.size(), static_cast<std::size_t>(spec.magazine));
    for (std::size_t i = 0; i < fills.size(); ++i) {
        if (i < rounds) {
            EXPECT_FLOAT_EQ(fills[i], 1.0f) << "pip " << i;
        } else {
            EXPECT_FLOAT_EQ(fills[i], 0.0f) << "pip " << i;
        }
    }
}

TEST(WeaponRowPipFillsTest, EmptyMagazineNotYetReloadingHasEveryPipEmpty) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    WeaponSpec const& spec = weaponSpec(WeaponType::k_pistol);
    state.weapons[slot_index] = WeaponType::k_pistol;
    state.magazine_rounds[slot_index] = 0;
    state.magazine_reload_remaining[slot_index] = 0 * ns;

    std::vector<float> const fills = weaponRowPipFills(state, InventorySlot::k_weapon_1);

    ASSERT_EQ(fills.size(), static_cast<std::size_t>(spec.magazine));
    for (float f : fills) EXPECT_FLOAT_EQ(f, 0.0f);
}

// PLAN-prenet-visual-fixes: reloading no longer sweeps the pips with the reload's own progress
// (ISSUES "Night4 leftovers" (a) -- a reloading row and a partly-spent row used to look alike);
// weaponRowPipFills' reloading case now returns exactly the same fills as the identical state with
// magazine_reload_remaining == 0, for every loaded-rounds count -- the progress itself moved to
// weaponRowReloadOverlay.
TEST(WeaponRowPipFillsTest, ReloadingWithNoRoundsLoadedMatchesNotReloading) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    WeaponSpec const& spec = weaponSpec(WeaponType::k_pistol);
    state.weapons[slot_index] = WeaponType::k_pistol;
    state.magazine_rounds[slot_index] = 0;
    state.magazine_reload_remaining[slot_index] = spec.magazine_reload / 2;

    PlayerState not_reloading = state;
    not_reloading.magazine_reload_remaining[slot_index] = 0 * ns;

    EXPECT_EQ(weaponRowPipFills(state, InventorySlot::k_weapon_1),
              weaponRowPipFills(not_reloading, InventorySlot::k_weapon_1));
}

TEST(WeaponRowPipFillsTest, ReloadingWithFullMagazineMatchesNotReloading) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    WeaponSpec const& spec = weaponSpec(WeaponType::k_pistol);
    state.weapons[slot_index] = WeaponType::k_pistol;
    state.magazine_rounds[slot_index] = spec.magazine;
    state.magazine_reload_remaining[slot_index] = spec.magazine_reload / 2;

    PlayerState not_reloading = state;
    not_reloading.magazine_reload_remaining[slot_index] = 0 * ns;

    EXPECT_EQ(weaponRowPipFills(state, InventorySlot::k_weapon_1),
              weaponRowPipFills(not_reloading, InventorySlot::k_weapon_1));
}

TEST(WeaponRowPipFillsTest, ReloadingWithPartialMagazineMatchesNotReloading) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    WeaponSpec const& spec = weaponSpec(WeaponType::k_pistol);
    auto const rounds = static_cast<std::uint8_t>(spec.magazine / 2);
    ASSERT_GT(rounds, 0) << "test setup: needs at least one loaded round";
    ASSERT_LT(rounds, spec.magazine) << "test setup: needs a genuinely partial magazine";
    state.weapons[slot_index] = WeaponType::k_pistol;
    state.magazine_rounds[slot_index] = rounds;
    state.magazine_reload_remaining[slot_index] = spec.magazine_reload / 2;

    PlayerState not_reloading = state;
    not_reloading.magazine_reload_remaining[slot_index] = 0 * ns;

    EXPECT_EQ(weaponRowPipFills(state, InventorySlot::k_weapon_1),
              weaponRowPipFills(not_reloading, InventorySlot::k_weapon_1));
}

TEST(WeaponRowPipFillsTest, ShotgunReadyIsTwoFullPips) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    state.weapons[slot_index] = WeaponType::k_shotgun;
    state.slot_cooldown_remaining[slot_index] = 0 * ns;

    std::vector<float> const fills = weaponRowPipFills(state, InventorySlot::k_weapon_1);

    ASSERT_EQ(fills.size(), 2u);
    EXPECT_FLOAT_EQ(fills[0], 1.0f);
    EXPECT_FLOAT_EQ(fills[1], 1.0f);
}

TEST(WeaponRowPipFillsTest, ShotgunMidCooldownIsTwoEqualPipsStrictlyBetweenZeroAndOne) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    WeaponSpec const& spec = weaponSpec(WeaponType::k_shotgun);
    state.weapons[slot_index] = WeaponType::k_shotgun;
    state.slot_cooldown_remaining[slot_index] = spec.fire_cooldown / 2;

    std::vector<float> const fills = weaponRowPipFills(state, InventorySlot::k_weapon_1);

    ASSERT_EQ(fills.size(), 2u);
    EXPECT_FLOAT_EQ(fills[0], fills[1]);
    EXPECT_GT(fills[0], 0.0f);
    EXPECT_LT(fills[0], 1.0f);
}

TEST(WeaponRowPipFillsTest, ShotgunJustFiredIsNearlyEmpty) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    WeaponSpec const& spec = weaponSpec(WeaponType::k_shotgun);
    state.weapons[slot_index] = WeaponType::k_shotgun;
    state.slot_cooldown_remaining[slot_index] =
        spec.fire_cooldown;  // the full cooldown, just fired

    std::vector<float> const fills = weaponRowPipFills(state, InventorySlot::k_weapon_1);

    ASSERT_EQ(fills.size(), 2u);
    EXPECT_LT(fills[0], 0.05f);
    EXPECT_LT(fills[1], 0.05f);
}

}  // namespace
}  // namespace unbound::render
