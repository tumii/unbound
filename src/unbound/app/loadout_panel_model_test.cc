#include "src/unbound/app/loadout_panel_model.hpp"

#include <algorithm>
#include <cstddef>
#include <iomanip>
#include <optional>
#include <sstream>
#include <string>

#include "gtest/gtest.h"
#include "src/unbound/app/loadout_screen_row.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/loadout_stats.hpp"
#include "unbound/common/suit/suit_type.hpp"

// loadoutPanelModel is a pure text-line builder over physics/loadout_stats.hpp's LoadoutStats --
// every assertion below compares against LoadoutStats/the physics tables rather than a pinned
// literal, except the panel's own documented per-line text shape (PLAN-loadout-screen-v2's own
// \detail on LoadoutPanelModel/loadoutPanelModel).
namespace unbound::app {
namespace {

bool anyLineContains(std::vector<std::string> const& lines, std::string const& needle) {
    return std::any_of(lines.begin(), lines.end(), [&](std::string const& line) {
        return line.find(needle) != std::string::npos;
    });
}

// -- suit_lines ---------------------------------------------------------------------------------

TEST(LoadoutPanelModelTest, SuitLinesFollowTheDocumentedOrderAndContentForAHeavyDefault) {
    LoadoutScreenRow const row{"Heavy", defaultLoadout(suit::SuitType::k_heavy)};
    LoadoutStats const stats = loadoutStats(row.loadout);
    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);

    ASSERT_EQ(model.suit_lines.size(), 7u);
    EXPECT_EQ(model.suit_lines[0], stats.suit_name);
    EXPECT_EQ(model.suit_lines[1], "Hitpoints " + std::to_string(stats.armor_max));
    EXPECT_EQ(model.suit_lines[2], "Shield " + std::to_string(stats.shield_max));
    EXPECT_EQ(model.suit_lines[3], "Energy " + std::to_string(stats.energy_max) + " (+" +
                                       std::to_string(stats.energy_regen_per_s) + "/s)");
    // mass_kg's own decimal formatting isn't pinned by the header doc beyond "Mass <mass_kg> kg",
    // so only the integer part and the surrounding text are checked here.
    EXPECT_TRUE(model.suit_lines[4].starts_with("Mass "));
    EXPECT_TRUE(model.suit_lines[4].ends_with(" kg"));
    EXPECT_NE(model.suit_lines[4].find(std::to_string(static_cast<int>(stats.mass_kg))),
              std::string::npos);
    EXPECT_EQ(model.suit_lines[5], "Thrusters " + std::to_string(stats.thruster_count));
    EXPECT_EQ(model.suit_lines[6], "Weapon slots " + std::to_string(stats.weapon_slot_count));
}

// -- capacity_rows --------------------------------------------------------------------------------

TEST(LoadoutPanelModelTest, CapacityRowsMirrorCapacityPipRowsWithPositionAndCategoryLabels) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_none;
    LoadoutScreenRow const row{"Heavy", loadout};
    LoadoutStats const stats = loadoutStats(row.loadout);
    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);

    ASSERT_EQ(model.capacity_rows.size(), stats.capacity_rows.size());
    bool saw_free = false;
    for (std::size_t i = 0; i < stats.capacity_rows.size(); ++i) {
        CapacityPipRow const& cap = stats.capacity_rows[i];
        std::string category;
        switch (cap.category) {
            case weapon::WeaponCategoryType::k_side_arm:
                category = "sidearm";
                break;
            case weapon::WeaponCategoryType::k_small:
                category = "small";
                break;
            case weapon::WeaponCategoryType::k_medium:
                category = "medium";
                break;
            case weapon::WeaponCategoryType::k_large:
                category = "large";
                break;
            default:
                FAIL() << "no melee/arm/none row";
        }
        std::string const number =
            cap.position.has_value()
                ? std::to_string(static_cast<int>(*cap.position) -
                                 static_cast<int>(InventorySlot::k_weapon_1) + 1)
                : std::string("-");
        saw_free = saw_free || !cap.position.has_value();
        EXPECT_EQ(model.capacity_rows[i].label, number + " " + category) << i;
        EXPECT_EQ(model.capacity_rows[i].pips, cap.pips) << i;
        EXPECT_EQ(model.capacity_rows[i].filled, cap.filled) << i;
    }
    EXPECT_TRUE(saw_free);
}

// -- weapon_cards ---------------------------------------------------------------------------------

WeaponCardView const* cardFor(LoadoutPanelModel const& model, InventorySlot slot) {
    for (WeaponCardView const& card : model.weapon_cards) {
        if (card.slot == slot) return &card;
    }
    return nullptr;
}

std::vector<std::string> cardTexts(WeaponCardView const& card) {
    std::vector<std::string> texts;
    for (StatLineView const& line : card.lines) texts.push_back(line.text);
    return texts;
}

// A splash weapon without a magazine (the mortar, the heavy default's own large-slot weapon): its
// card has a "splash" line and no "magazine" line.
TEST(LoadoutPanelModelTest, SplashWeaponCardShowsSplashLineButNoMagazineLine) {
    LoadoutScreenRow const row{"Heavy", defaultLoadout(suit::SuitType::k_heavy)};
    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);
    WeaponCardView const* card = cardFor(model, InventorySlot::k_weapon_4);
    ASSERT_NE(card, nullptr);
    EXPECT_FALSE(card->lines.empty());
    EXPECT_TRUE(anyLineContains(cardTexts(*card), "splash"));
    EXPECT_FALSE(anyLineContains(cardTexts(*card), "magazine"));
}

// An empty numbered position gets no card.
TEST(LoadoutPanelModelTest, EmptyPositionHasNoCard) {
    Loadout const light = defaultLoadout(suit::SuitType::k_light);
    ASSERT_EQ(light.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)],
              weapon::WeaponType::k_none);
    LoadoutScreenRow const row{"Light", light};
    LoadoutPanelModel const model = loadoutPanelModel(row, InventorySlot::k_weapon_3);
    EXPECT_EQ(cardFor(model, InventorySlot::k_weapon_3), nullptr);
}

// The melee card always exists; the default blade's card has no lines.
TEST(LoadoutPanelModelTest, BladeMeleeCardHasNoLines) {
    LoadoutScreenRow const row{"Heavy", defaultLoadout(suit::SuitType::k_heavy)};
    LoadoutPanelModel const model = loadoutPanelModel(row, InventorySlot::k_melee);
    WeaponCardView const* card = cardFor(model, InventorySlot::k_melee);
    ASSERT_NE(card, nullptr);
    EXPECT_TRUE(card->lines.empty());
    EXPECT_TRUE(card->focused);
}

// PLAN-night8-shock-lance: the shock lance's melee card shows meleeStatLines minus its name line.
TEST(LoadoutPanelModelTest, ShockLanceMeleeCardShowsMeleeStatLinesWithoutName) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_shock_lance;
    LoadoutScreenRow const row{"Heavy", loadout};
    LoadoutPanelModel const model = loadoutPanelModel(row, InventorySlot::k_melee);
    WeaponCardView const* card = cardFor(model, InventorySlot::k_melee);
    ASSERT_NE(card, nullptr);
    std::vector<std::string> expected = meleeStatLines(weapon::WeaponType::k_shock_lance);
    ASSERT_FALSE(expected.empty());
    expected.erase(expected.begin());
    EXPECT_EQ(cardTexts(*card), expected);
    EXPECT_FALSE(card->lines.empty());
}

// PLAN-loadout-screen-v2 fix round 1: shots_per_second prints to two decimal places so rate *
// per-hit visibly agrees with dps for a slow-firing weapon.
TEST(LoadoutPanelModelTest, WeaponRateLinePrintsShotsPerSecondToTwoDecimalPlaces) {
    LoadoutScreenRow const row{"Heavy", defaultLoadout(suit::SuitType::k_heavy)};
    LoadoutStats const stats = loadoutStats(row.loadout);
    std::size_t const large_index = static_cast<std::size_t>(InventorySlot::k_weapon_4);
    ASSERT_TRUE(stats.weapons[large_index].has_value());

    std::ostringstream expected_rate;
    expected_rate << std::fixed << std::setprecision(2)
                  << stats.weapons[large_index]->shots_per_second;
    std::string const expected = "rate " + expected_rate.str() + "/s";

    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);
    WeaponCardView const* card = cardFor(model, InventorySlot::k_weapon_4);
    ASSERT_NE(card, nullptr);
    std::vector<std::string> const texts = cardTexts(*card);
    EXPECT_NE(std::find(texts.begin(), texts.end(), expected), texts.end()) << expected;
}

// Acceptance criterion 2: a heavy with mediums in positions 1 and 2 reads "1 medium" fully filled
// and "2 large" filled with a medium's pips.
TEST(LoadoutPanelModelTest, HeavyWithTwoMediumsLabelsMediumAndLargeRowsByPosition) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    for (InventorySlot const s : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                  InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        loadout.weapons[static_cast<std::size_t>(s)] = weapon::WeaponType::k_none;
    }
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_disc_launcher_m;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_disc_launcher_m;
    LoadoutPanelModel const model = loadoutPanelModel({"Heavy", loadout}, std::nullopt);

    std::uint8_t const medium = capacityPipCount(weapon::WeaponCategoryType::k_medium);
    std::uint8_t const large = capacityPipCount(weapon::WeaponCategoryType::k_large);
    auto const find = [&](std::string const& label) {
        return std::find_if(model.capacity_rows.begin(), model.capacity_rows.end(),
                            [&](CapacityRowView const& r) { return r.label == label; });
    };
    auto const m = find("1 medium");
    ASSERT_NE(m, model.capacity_rows.end());
    EXPECT_EQ(m->pips, medium);
    EXPECT_EQ(m->filled, medium);
    auto const l = find("2 large");
    ASSERT_NE(l, model.capacity_rows.end());
    EXPECT_EQ(l->pips, large);
    EXPECT_EQ(l->filled, medium);
    EXPECT_NE(find("- sidearm"), model.capacity_rows.end());
    EXPECT_NE(find("- small"), model.capacity_rows.end());
}

// -- grenade_lines --------------------------------------------------------------------------------

TEST(LoadoutPanelModelTest, GrenadeLinesAreTheChassisThenPayloadDescriptionForTheGrenadeArm) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_medium);
    setArmItem(loadout, ArmItem::k_grenade);
    setGrenade(loadout, weapon::armThrowWeapon(weapon::ImpactBehavior::k_sticky,
                                               weapon::PayloadType::k_shock));
    LoadoutPanelModel const model = loadoutPanelModel({"Medium", loadout}, std::nullopt);
    ASSERT_EQ(model.grenade_lines.size(), 2u);
    EXPECT_EQ(model.grenade_lines[0], grenadeChassisDescription(weapon::ImpactBehavior::k_sticky));
    EXPECT_EQ(model.grenade_lines[1], grenadePayloadDescription(weapon::PayloadType::k_shock));
}

TEST(LoadoutPanelModelTest, GrenadeLinesFollowTheRowsOwnGrenade) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_light);
    setArmItem(loadout, ArmItem::k_grenade);
    setGrenade(loadout, weapon::armThrowWeapon(weapon::ImpactBehavior::k_impact,
                                               weapon::PayloadType::k_impulse));
    LoadoutPanelModel const model = loadoutPanelModel({"Light", loadout}, std::nullopt);
    ASSERT_EQ(model.grenade_lines.size(), 2u);
    EXPECT_EQ(model.grenade_lines[0], grenadeChassisDescription(weapon::ImpactBehavior::k_impact));
    EXPECT_EQ(model.grenade_lines[1], grenadePayloadDescription(weapon::PayloadType::k_impulse));
}

TEST(LoadoutPanelModelTest, GrenadeLinesAreEmptyForEveryOtherArmItem) {
    for (ArmItem const item :
         {ArmItem::k_protector_turret, ArmItem::k_weapon, ArmItem::k_grapple}) {
        Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
        setArmItem(loadout, item);
        if (item == ArmItem::k_weapon) {
            loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
                weapon::WeaponType::k_railgun;
        }
        LoadoutPanelModel const model = loadoutPanelModel({"Heavy", loadout}, std::nullopt);
        EXPECT_TRUE(model.grenade_lines.empty()) << static_cast<int>(item);
    }
}

// -- warning ----------------------------------------------------------------------------------

TEST(LoadoutPanelModelTest, WarningAbsentWhenArmItemIsTheUtilityGrenade) {
    LoadoutScreenRow const row{"Light",
                               defaultLoadout(suit::SuitType::k_light)};  // arm_item defaults
                                                                          // to k_grenade
    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);
    EXPECT_FALSE(model.warning.has_value());
}

TEST(LoadoutPanelModelTest, WarningPresentAndEqualToKArmFlagWarningWhenArmItemIsWeapon) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_light);
    setArmItem(loadout, ArmItem::k_weapon);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_railgun;
    LoadoutScreenRow const row{"Light", loadout};
    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);
    ASSERT_TRUE(model.warning.has_value());
    EXPECT_EQ(*model.warning, k_arm_flag_warning);
}

}  // namespace
}  // namespace unbound::app
