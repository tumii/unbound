/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/weapon_pips.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"

// weaponRowPipFills' own doc contract: the pistol is the magazine exemplar
// (magazineRounds(k_pistol) == k_weapon_row_max_pips exactly, so its whole magazine always draws as
// pips), the shotgun is the fixed two-pip exemplar, and a plain-cooldown weapon (chaingun S) is the
// empty-vector exemplar -- every count/duration read from weapon::describe, never a literal
// 12/100ms/1s.
namespace unbound::render {
namespace {

TEST(WeaponRowPipFillsTest, NonMagazineNonShotgunWeaponIsEmpty) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_chaingun_s;
    ASSERT_FALSE(hasMagazine(weapon::WeaponType::k_chaingun_s)) << "test setup";

    EXPECT_TRUE(weaponRowPipFills(state, InventorySlot::k_weapon_1).empty());
}

TEST(WeaponRowPipFillsTest, MeleeSlotIsEmpty) {
    PlayerState const state;  // slot 0 defaults to k_sword, which never has a magazine
    EXPECT_TRUE(weaponRowPipFills(state, InventorySlot::k_melee).empty());
}

TEST(WeaponRowPipFillsTest, FullMagazineNotReloadingHasEveryPipFilled) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_pistol);
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_pistol;
    state.live.slots.magazine_rounds[slot_index] = magazineRounds(spec.type);
    state.live.slots.magazine_reload_remaining[slot_index] = 0 * ns;

    std::vector<float> const fills = weaponRowPipFills(state, InventorySlot::k_weapon_1);

    ASSERT_EQ(fills.size(), static_cast<std::size_t>(magazineRounds(spec.type)));
    for (float f : fills) EXPECT_FLOAT_EQ(f, 1.0f);
}

TEST(WeaponRowPipFillsTest, PartlySpentMagazineNotReloadingFillsExactlyTheRoundsCount) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_pistol);
    auto const rounds = static_cast<std::uint8_t>(magazineRounds(spec.type) / 2);
    ASSERT_GT(rounds, 0) << "test setup: needs at least one loaded round";
    ASSERT_LT(rounds, magazineRounds(spec.type))
        << "test setup: needs a genuinely partial magazine";
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_pistol;
    state.live.slots.magazine_rounds[slot_index] = rounds;
    state.live.slots.magazine_reload_remaining[slot_index] = 0 * ns;

    std::vector<float> const fills = weaponRowPipFills(state, InventorySlot::k_weapon_1);

    ASSERT_EQ(fills.size(), static_cast<std::size_t>(magazineRounds(spec.type)));
    for (std::size_t i = 0; i < fills.size(); ++i) {
        if (i < rounds) {
            EXPECT_FLOAT_EQ(fills[i], 1.0f) << "pip " << i;
        } else {
            EXPECT_FLOAT_EQ(fills[i], 0.0f) << "pip " << i;
        }
    }
}

TEST(WeaponRowPipFillsTest, AWholePistolMagazineDrawsAsPips) {
    EXPECT_EQ(magazineRounds(weapon::WeaponType::k_pistol), k_weapon_row_max_pips);
}

TEST(WeaponRowPipFillsTest, OneRoundFiredEmptiesOnlyTheLastPistolPip) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    std::uint8_t const full = magazineRounds(weapon::WeaponType::k_pistol);
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_pistol;
    state.live.slots.magazine_rounds[slot_index] = static_cast<std::uint8_t>(full - 1);
    state.live.slots.magazine_reload_remaining[slot_index] = 0 * ns;

    std::vector<float> const fills = weaponRowPipFills(state, InventorySlot::k_weapon_1);

    ASSERT_EQ(fills.size(), static_cast<std::size_t>(full));
    for (std::size_t i = 0; i + 1 < fills.size(); ++i) EXPECT_FLOAT_EQ(fills[i], 1.0f) << i;
    EXPECT_FLOAT_EQ(fills.back(), 0.0f);
}

TEST(WeaponRowPipFillsTest, EmptyMagazineNotYetReloadingHasEveryPipEmpty) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_pistol);
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_pistol;
    state.live.slots.magazine_rounds[slot_index] = 0;
    state.live.slots.magazine_reload_remaining[slot_index] = 0 * ns;

    std::vector<float> const fills = weaponRowPipFills(state, InventorySlot::k_weapon_1);

    ASSERT_EQ(fills.size(), static_cast<std::size_t>(magazineRounds(spec.type)));
    for (float f : fills) EXPECT_FLOAT_EQ(f, 0.0f);
}

// Reloading does not sweep the pips with the reload's own progress, so a reloading row and a
// partly-spent row never look alike: weaponRowPipFills' reloading case returns exactly the same
// fills as the identical state with magazine_reload_remaining == 0, for every loaded-rounds count
// -- the progress itself is weaponRowReloadOverlay's.
TEST(WeaponRowPipFillsTest, ReloadingWithNoRoundsLoadedMatchesNotReloading) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_pistol);
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_pistol;
    state.live.slots.magazine_rounds[slot_index] = 0;
    state.live.slots.magazine_reload_remaining[slot_index] = magazineReload(spec.type) / 2;

    PlayerState not_reloading = state;
    not_reloading.live.slots.magazine_reload_remaining[slot_index] = 0 * ns;

    EXPECT_EQ(weaponRowPipFills(state, InventorySlot::k_weapon_1),
              weaponRowPipFills(not_reloading, InventorySlot::k_weapon_1));
}

TEST(WeaponRowPipFillsTest, ReloadingWithFullMagazineMatchesNotReloading) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_pistol);
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_pistol;
    state.live.slots.magazine_rounds[slot_index] = magazineRounds(spec.type);
    state.live.slots.magazine_reload_remaining[slot_index] = magazineReload(spec.type) / 2;

    PlayerState not_reloading = state;
    not_reloading.live.slots.magazine_reload_remaining[slot_index] = 0 * ns;

    EXPECT_EQ(weaponRowPipFills(state, InventorySlot::k_weapon_1),
              weaponRowPipFills(not_reloading, InventorySlot::k_weapon_1));
}

TEST(WeaponRowPipFillsTest, ReloadingWithPartialMagazineMatchesNotReloading) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_pistol);
    auto const rounds = static_cast<std::uint8_t>(magazineRounds(spec.type) / 2);
    ASSERT_GT(rounds, 0) << "test setup: needs at least one loaded round";
    ASSERT_LT(rounds, magazineRounds(spec.type))
        << "test setup: needs a genuinely partial magazine";
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_pistol;
    state.live.slots.magazine_rounds[slot_index] = rounds;
    state.live.slots.magazine_reload_remaining[slot_index] = magazineReload(spec.type) / 2;

    PlayerState not_reloading = state;
    not_reloading.live.slots.magazine_reload_remaining[slot_index] = 0 * ns;

    EXPECT_EQ(weaponRowPipFills(state, InventorySlot::k_weapon_1),
              weaponRowPipFills(not_reloading, InventorySlot::k_weapon_1));
}

TEST(WeaponRowPipFillsTest, ShotgunReadyIsTwoFullPips) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_shotgun;
    state.live.slots.cooldown_remaining[slot_index] = 0 * ns;

    std::vector<float> const fills = weaponRowPipFills(state, InventorySlot::k_weapon_1);

    ASSERT_EQ(fills.size(), 2u);
    EXPECT_FLOAT_EQ(fills[0], 1.0f);
    EXPECT_FLOAT_EQ(fills[1], 1.0f);
}

TEST(WeaponRowPipFillsTest, ShotgunMidCooldownIsTwoEqualPipsStrictlyBetweenZeroAndOne) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_shotgun);
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_shotgun;
    state.live.slots.cooldown_remaining[slot_index] = spec.cooldown / 2;

    std::vector<float> const fills = weaponRowPipFills(state, InventorySlot::k_weapon_1);

    ASSERT_EQ(fills.size(), 2u);
    EXPECT_FLOAT_EQ(fills[0], fills[1]);
    EXPECT_GT(fills[0], 0.0f);
    EXPECT_LT(fills[0], 1.0f);
}

TEST(WeaponRowPipFillsTest, ShotgunJustFiredIsNearlyEmpty) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_shotgun);
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_shotgun;
    state.live.slots.cooldown_remaining[slot_index] =
        spec.cooldown;  // the full cooldown, just fired

    std::vector<float> const fills = weaponRowPipFills(state, InventorySlot::k_weapon_1);

    ASSERT_EQ(fills.size(), 2u);
    EXPECT_LT(fills[0], 0.05f);
    EXPECT_LT(fills[1], 0.05f);
}

// weaponRowReloadOverlay's own doc contract: the reload progress a magazine row draws OVER its pip
// row (see weaponRowPipFills' own \detail above -- the pips themselves do not sweep). The pistol is
// again the pip-sized magazine exemplar; the shotgun and a plain-cooldown weapon (chaingun S) are
// the two "carries its own reload elsewhere" classes; an empty slot is the "nothing to overlay"
// class. No catalogue row's magazine exceeds k_weapon_row_max_pips today (the impaler L's 6 is the
// largest), so the "magazine too large for pips" nullopt class is not exercised here.

TEST(WeaponRowReloadOverlayTest, MagazineAtTheStartOfItsReloadOverlayIsZero) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_pistol);
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_pistol;
    state.live.slots.magazine_rounds[slot_index] = 0;
    state.live.slots.magazine_reload_remaining[slot_index] = magazineReload(spec.type);

    std::optional<float> const overlay = weaponRowReloadOverlay(state, InventorySlot::k_weapon_1);

    ASSERT_TRUE(overlay.has_value());
    EXPECT_FLOAT_EQ(*overlay, 0.0f);
}

TEST(WeaponRowReloadOverlayTest, MagazineHalfwayThroughItsReloadOverlayIsHalf) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_pistol);
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_pistol;
    state.live.slots.magazine_rounds[slot_index] = 0;
    state.live.slots.magazine_reload_remaining[slot_index] = magazineReload(spec.type) / 2;

    std::optional<float> const overlay = weaponRowReloadOverlay(state, InventorySlot::k_weapon_1);

    ASSERT_TRUE(overlay.has_value());
    EXPECT_FLOAT_EQ(*overlay, 0.5f);
}

TEST(WeaponRowReloadOverlayTest, MagazineJustBeforeItsReloadFinishesOverlayIsBelowOneAndAboveHalf) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_pistol);
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_pistol;
    state.live.slots.magazine_rounds[slot_index] = 0;
    state.live.slots.magazine_reload_remaining[slot_index] = magazineReload(spec.type) / 100;
    ASSERT_GT(state.live.slots.magazine_reload_remaining[slot_index], 0 * ns) << "test setup";

    std::optional<float> const overlay = weaponRowReloadOverlay(state, InventorySlot::k_weapon_1);

    ASSERT_TRUE(overlay.has_value());
    EXPECT_GT(*overlay, 0.5f);
    EXPECT_LT(*overlay, 1.0f);
}

// \detail: "std::nullopt for: a magazine weapon that is not reloading" -- remaining == 0 regardless
// of how many rounds are loaded.
TEST(WeaponRowReloadOverlayTest, MagazineNotReloadingOverlayIsNullopt) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_pistol);
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_pistol;
    state.live.slots.magazine_rounds[slot_index] = magazineRounds(spec.type);
    state.live.slots.magazine_reload_remaining[slot_index] = 0 * ns;

    EXPECT_FALSE(weaponRowReloadOverlay(state, InventorySlot::k_weapon_1).has_value());
}

// \detail: "std::nullopt for: ... the shotgun (its two pips carry its own reload)".
TEST(WeaponRowReloadOverlayTest, ShotgunMidCooldownOverlayIsNullopt) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_shotgun);
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_shotgun;
    state.live.slots.cooldown_remaining[slot_index] = spec.cooldown / 2;

    EXPECT_FALSE(weaponRowReloadOverlay(state, InventorySlot::k_weapon_1).has_value());
}

// \detail: "std::nullopt for: ... every non-magazine weapon".
TEST(WeaponRowReloadOverlayTest, NonMagazineWeaponMidCooldownOverlayIsNullopt) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_chaingun_s);
    ASSERT_FALSE(hasMagazine(weapon::WeaponType::k_chaingun_s)) << "test setup";
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_chaingun_s;
    state.live.slots.cooldown_remaining[slot_index] = spec.cooldown / 2;

    EXPECT_FALSE(weaponRowReloadOverlay(state, InventorySlot::k_weapon_1).has_value());
}

// \detail: "std::nullopt for: ... an empty slot". PlayerState's own weapons array
// defaults every entry to k_sword (AgentLoadout's `weapons = k_all_melee_weapons`), not k_none,
// so an empty slot must be set explicitly.
TEST(WeaponRowReloadOverlayTest, EmptySlotOverlayIsNullopt) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_none;

    EXPECT_FALSE(weaponRowReloadOverlay(state, InventorySlot::k_weapon_1).has_value());
}

// Smoke (test contract): a magazine weapon's row through one full reload cycle -- empty with the
// reload running reads as empty pips plus a mid overlay; once the sim's own reload rule has
// refilled the magazine and cleared the remaining-time field, the row reads as full pips with no
// overlay at all. Exercises weaponRowPipFills and weaponRowReloadOverlay together, the same two
// calls hud.cpp's draw_row makes for one row.
TEST(WeaponRowPipsAndReloadOverlayTest, ReloadInProgressThenCompleteMatchesPipsAndOverlayTogether) {
    PlayerState state;
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_pistol);
    state.spawn.loadout.weapons[slot_index] = weapon::WeaponType::k_pistol;

    state.live.slots.magazine_rounds[slot_index] = 0;
    state.live.slots.magazine_reload_remaining[slot_index] = magazineReload(spec.type) / 2;

    std::vector<float> const reloading_fills = weaponRowPipFills(state, InventorySlot::k_weapon_1);
    ASSERT_EQ(reloading_fills.size(), static_cast<std::size_t>(magazineRounds(spec.type)));
    for (float f : reloading_fills) EXPECT_FLOAT_EQ(f, 0.0f);
    std::optional<float> const reloading_overlay =
        weaponRowReloadOverlay(state, InventorySlot::k_weapon_1);
    ASSERT_TRUE(reloading_overlay.has_value());
    EXPECT_GT(*reloading_overlay, 0.0f);
    EXPECT_LT(*reloading_overlay, 1.0f);

    // The reload finishes: the sim refills the magazine and zeroes the remaining-time field
    // (mirrored here rather than driven through stepWorld -- this leaf takes PlayerState as data).
    state.live.slots.magazine_reload_remaining[slot_index] = 0 * ns;
    state.live.slots.magazine_rounds[slot_index] = magazineRounds(spec.type);

    std::vector<float> const done_fills = weaponRowPipFills(state, InventorySlot::k_weapon_1);
    ASSERT_EQ(done_fills.size(), static_cast<std::size_t>(magazineRounds(spec.type)));
    for (float f : done_fills) EXPECT_FLOAT_EQ(f, 1.0f);
    EXPECT_FALSE(weaponRowReloadOverlay(state, InventorySlot::k_weapon_1).has_value());
}

TEST(WeaponRowPipFillsTest, ImpalerXsDrawsOnePipAndItsReloadOverlay) {
    PlayerState state;
    std::size_t const i = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    weapon::WeaponType const gun = weapon::WeaponType::k_impaler_xs;
    state.spawn.loadout.weapons[i] = gun;
    state.live.slots.magazine_rounds[i] = 1;
    std::vector<float> const loaded = weaponRowPipFills(state, InventorySlot::k_weapon_1);
    ASSERT_EQ(loaded.size(), 1u);
    EXPECT_FLOAT_EQ(loaded[0], 1.0f);
    EXPECT_FALSE(weaponRowReloadOverlay(state, InventorySlot::k_weapon_1).has_value());

    state.live.slots.magazine_rounds[i] = 0;
    state.live.slots.magazine_reload_remaining[i] = magazineReload(gun) / 2;
    std::vector<float> const spent = weaponRowPipFills(state, InventorySlot::k_weapon_1);
    ASSERT_EQ(spent.size(), 1u);
    EXPECT_FLOAT_EQ(spent[0], 0.0f);
    EXPECT_TRUE(weaponRowReloadOverlay(state, InventorySlot::k_weapon_1).has_value());
}

}  // namespace
}  // namespace unbound::render
