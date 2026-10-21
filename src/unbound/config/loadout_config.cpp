#include "src/unbound/config/loadout_config.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/config/game_config_fields.hpp"
// ISSUE 26-09-03-08 Render include and BUILD dep hygiene after the header extraction
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"

namespace unbound::app {

namespace {

struct LoadoutFieldRefs {
    std::string GameConfig::* name;
    std::string GameConfig::* suit;
    std::string GameConfig::* melee;
    std::string GameConfig::* weapon_1;
    std::string GameConfig::* weapon_2;
    std::string GameConfig::* weapon_3;
    std::string GameConfig::* weapon_4;
    std::string GameConfig::* grenade_chassis;
    std::string GameConfig::* grenade_payload;
    std::string GameConfig::* arm_item;
    std::string GameConfig::* arm_weapon;
};

/// \brief The i-th (1-based) loadout's GameConfig member pointers.
/// \pre `1 <= i && i <= 9`; an out-of-range `i` falls back to loadout 1's fields.
constexpr LoadoutFieldRefs loadoutFieldRefs(int i) {
    switch (i) {
        case 1:
            return {&GameConfig::loadout_1_name,
                    &GameConfig::loadout_1_suit,
                    &GameConfig::loadout_1_melee,
                    &GameConfig::loadout_1_weapon_1,
                    &GameConfig::loadout_1_weapon_2,
                    &GameConfig::loadout_1_weapon_3,
                    &GameConfig::loadout_1_weapon_4,
                    &GameConfig::loadout_1_grenade_chassis,
                    &GameConfig::loadout_1_grenade_payload,
                    &GameConfig::loadout_1_arm_item,
                    &GameConfig::loadout_1_arm_weapon};
        case 2:
            return {&GameConfig::loadout_2_name,
                    &GameConfig::loadout_2_suit,
                    &GameConfig::loadout_2_melee,
                    &GameConfig::loadout_2_weapon_1,
                    &GameConfig::loadout_2_weapon_2,
                    &GameConfig::loadout_2_weapon_3,
                    &GameConfig::loadout_2_weapon_4,
                    &GameConfig::loadout_2_grenade_chassis,
                    &GameConfig::loadout_2_grenade_payload,
                    &GameConfig::loadout_2_arm_item,
                    &GameConfig::loadout_2_arm_weapon};
        case 3:
            return {&GameConfig::loadout_3_name,
                    &GameConfig::loadout_3_suit,
                    &GameConfig::loadout_3_melee,
                    &GameConfig::loadout_3_weapon_1,
                    &GameConfig::loadout_3_weapon_2,
                    &GameConfig::loadout_3_weapon_3,
                    &GameConfig::loadout_3_weapon_4,
                    &GameConfig::loadout_3_grenade_chassis,
                    &GameConfig::loadout_3_grenade_payload,
                    &GameConfig::loadout_3_arm_item,
                    &GameConfig::loadout_3_arm_weapon};
        case 4:
            return {&GameConfig::loadout_4_name,
                    &GameConfig::loadout_4_suit,
                    &GameConfig::loadout_4_melee,
                    &GameConfig::loadout_4_weapon_1,
                    &GameConfig::loadout_4_weapon_2,
                    &GameConfig::loadout_4_weapon_3,
                    &GameConfig::loadout_4_weapon_4,
                    &GameConfig::loadout_4_grenade_chassis,
                    &GameConfig::loadout_4_grenade_payload,
                    &GameConfig::loadout_4_arm_item,
                    &GameConfig::loadout_4_arm_weapon};
        case 5:
            return {&GameConfig::loadout_5_name,
                    &GameConfig::loadout_5_suit,
                    &GameConfig::loadout_5_melee,
                    &GameConfig::loadout_5_weapon_1,
                    &GameConfig::loadout_5_weapon_2,
                    &GameConfig::loadout_5_weapon_3,
                    &GameConfig::loadout_5_weapon_4,
                    &GameConfig::loadout_5_grenade_chassis,
                    &GameConfig::loadout_5_grenade_payload,
                    &GameConfig::loadout_5_arm_item,
                    &GameConfig::loadout_5_arm_weapon};
        case 6:
            return {&GameConfig::loadout_6_name,
                    &GameConfig::loadout_6_suit,
                    &GameConfig::loadout_6_melee,
                    &GameConfig::loadout_6_weapon_1,
                    &GameConfig::loadout_6_weapon_2,
                    &GameConfig::loadout_6_weapon_3,
                    &GameConfig::loadout_6_weapon_4,
                    &GameConfig::loadout_6_grenade_chassis,
                    &GameConfig::loadout_6_grenade_payload,
                    &GameConfig::loadout_6_arm_item,
                    &GameConfig::loadout_6_arm_weapon};
        case 7:
            return {&GameConfig::loadout_7_name,
                    &GameConfig::loadout_7_suit,
                    &GameConfig::loadout_7_melee,
                    &GameConfig::loadout_7_weapon_1,
                    &GameConfig::loadout_7_weapon_2,
                    &GameConfig::loadout_7_weapon_3,
                    &GameConfig::loadout_7_weapon_4,
                    &GameConfig::loadout_7_grenade_chassis,
                    &GameConfig::loadout_7_grenade_payload,
                    &GameConfig::loadout_7_arm_item,
                    &GameConfig::loadout_7_arm_weapon};
        case 8:
            return {&GameConfig::loadout_8_name,
                    &GameConfig::loadout_8_suit,
                    &GameConfig::loadout_8_melee,
                    &GameConfig::loadout_8_weapon_1,
                    &GameConfig::loadout_8_weapon_2,
                    &GameConfig::loadout_8_weapon_3,
                    &GameConfig::loadout_8_weapon_4,
                    &GameConfig::loadout_8_grenade_chassis,
                    &GameConfig::loadout_8_grenade_payload,
                    &GameConfig::loadout_8_arm_item,
                    &GameConfig::loadout_8_arm_weapon};
        case 9:
            return {&GameConfig::loadout_9_name,
                    &GameConfig::loadout_9_suit,
                    &GameConfig::loadout_9_melee,
                    &GameConfig::loadout_9_weapon_1,
                    &GameConfig::loadout_9_weapon_2,
                    &GameConfig::loadout_9_weapon_3,
                    &GameConfig::loadout_9_weapon_4,
                    &GameConfig::loadout_9_grenade_chassis,
                    &GameConfig::loadout_9_grenade_payload,
                    &GameConfig::loadout_9_arm_item,
                    &GameConfig::loadout_9_arm_weapon};
        default:
            return {&GameConfig::loadout_1_name,
                    &GameConfig::loadout_1_suit,
                    &GameConfig::loadout_1_melee,
                    &GameConfig::loadout_1_weapon_1,
                    &GameConfig::loadout_1_weapon_2,
                    &GameConfig::loadout_1_weapon_3,
                    &GameConfig::loadout_1_weapon_4,
                    &GameConfig::loadout_1_grenade_chassis,
                    &GameConfig::loadout_1_grenade_payload,
                    &GameConfig::loadout_1_arm_item,
                    &GameConfig::loadout_1_arm_weapon};
    }
}

std::string weaponConfigName(weapon::WeaponType weapon) {
    return std::string(weapon::name(weapon));
}

// The four config-facing numbered weapon positions paired with the config key suffix
// installLoadoutChoices writes into, in the order Loadout::weapons indexes them.
// A position carries no size of its own, so every position offers the
// SAME choice list (every non-melee table row) -- filtering by what actually fits happens in the
// loadout screen (weaponFitsLoadout) and nowhere in this schema.
constexpr std::array<char const*, 4> k_weapon_slot_suffixes = {"_weapon_1", "_weapon_2",
                                                               "_weapon_3", "_weapon_4"};

}  // namespace

void installLoadoutChoices() {
    std::vector<std::string_view> suit_choices;
    for (suit::SuitDescription const& row : suit::k_suits) suit_choices.push_back(row.name);
    for (int i = 1; i <= 9; ++i) {
        setEnumFieldChoices("loadout_" + std::to_string(i) + "_suit", suit_choices);
    }
    // The melee slot's own choice list -- every row whose own catalogue
    // category IS melee, EXCLUDING an arm throwable (`weapon::isArmThrowable`)/`k_none` (both also
    // carry the neutral `weapon::WeaponCategoryType::k_melee` filler value on their own row,
    // without being real melee-slot occupants -- see their own rows' comments in weapon_table.hpp),
    // no "none" entry (the melee slot may never sit empty).
    std::vector<std::string_view> melee_choices;
    for (weapon::WeaponDescription const& row : weapon::k_weapons) {
        if (row.category != weapon::WeaponCategoryType::k_melee) continue;
        if (weapon::isArmItemWeapon(row.type) || row.type == weapon::WeaponType::k_none) continue;
        melee_choices.push_back(weapon::name(row.type));
    }
    for (int i = 1; i <= 9; ++i) {
        setEnumFieldChoices("loadout_" + std::to_string(i) + "_melee", melee_choices);
    }
    std::vector<std::string_view> position_choices = {"none"};
    for (weapon::WeaponDescription const& row : weapon::k_weapons) {
        if (row.category == weapon::WeaponCategoryType::k_melee ||
            weapon::isArmItemWeapon(row.type) || row.type == weapon::WeaponType::k_none) {
            continue;
        }
        position_choices.push_back(weapon::name(row.type));
    }
    for (char const* suffix : k_weapon_slot_suffixes) {
        for (int i = 1; i <= 9; ++i) {
            setEnumFieldChoices("loadout_" + std::to_string(i) + suffix, position_choices);
        }
    }
    // The arm weapon: the arm slot has no suit dependency
    // (suitHasSlot(suit, k_arm) is true for every suit) and its own fixed capacity (sidearm or
    // small category, or an arm_only row like the railgun) -- independent of the four
    // numbered positions above.
    std::vector<std::string_view> arm_weapon_choices = {"none"};
    for (weapon::WeaponDescription const& row : weapon::k_weapons) {
        if (row.category == weapon::WeaponCategoryType::k_melee ||
            weapon::isArmItemWeapon(row.type) || row.type == weapon::WeaponType::k_none) {
            continue;
        }
        if (weapon::isArmOnly(row.type) || row.category == weapon::WeaponCategoryType::k_side_arm ||
            row.category == weapon::WeaponCategoryType::k_small) {
            arm_weapon_choices.push_back(weapon::name(row.type));
        }
    }
    for (int i = 1; i <= 9; ++i) {
        setEnumFieldChoices("loadout_" + std::to_string(i) + "_arm_weapon", arm_weapon_choices);
    }
}

Loadout loadoutFromTokens(LoadoutTokens const& tokens) {
    Loadout loadout;
    loadout.suit = suit::suitFromName(tokens.suit).value_or(suit::SuitType::k_light);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::weaponFromName(tokens.melee).value_or(weapon::WeaponType::k_none);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::weaponFromName(tokens.weapon_1).value_or(weapon::WeaponType::k_none);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::weaponFromName(tokens.weapon_2).value_or(weapon::WeaponType::k_none);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::weaponFromName(tokens.weapon_3).value_or(weapon::WeaponType::k_none);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::weaponFromName(tokens.weapon_4).value_or(weapon::WeaponType::k_none);
    weapon::WeaponType const throwable =
        armThrowFromNames(tokens.grenade_chassis, tokens.grenade_payload);
    setArmChoices(loadout, armItemFromToken(tokens.arm_item), weapon::behavior(throwable),
                  weapon::payload(throwable),
                  weapon::weaponFromName(tokens.arm_weapon).value_or(weapon::WeaponType::k_none));
    return sanitizeLoadout(loadout);
}

LoadoutTokens loadoutTokens(Loadout const& loadout) {
    LoadoutTokens tokens;
    tokens.suit = std::string(suit::name(loadout.suit));
    tokens.melee =
        weaponConfigName(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)]);
    tokens.weapon_1 =
        weaponConfigName(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)]);
    tokens.weapon_2 =
        weaponConfigName(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)]);
    tokens.weapon_3 =
        weaponConfigName(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)]);
    tokens.weapon_4 =
        weaponConfigName(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)]);
    ArmItem const item = armItem(loadout);
    weapon::WeaponType const arm = armWeapon(loadout);
    weapon::WeaponType const throwable =
        weapon::isArmThrowable(arm) ? arm : weapon::k_default_arm_throw;
    tokens.grenade_chassis = std::string(weapon::name(weapon::behavior(throwable)));
    tokens.grenade_payload = std::string(weapon::name(weapon::payload(throwable)));
    tokens.arm_item = std::string(armItemToken(item));
    tokens.arm_weapon =
        weaponConfigName(item == ArmItem::k_weapon ? arm : weapon::WeaponType::k_none);
    return tokens;
}

Loadout loadoutFromConfig(GameConfig const& config, int i) {
    LoadoutFieldRefs const refs = loadoutFieldRefs(i);
    return loadoutFromTokens(LoadoutTokens{
        .suit = config.*refs.suit,
        .melee = config.*refs.melee,
        .weapon_1 = config.*refs.weapon_1,
        .weapon_2 = config.*refs.weapon_2,
        .weapon_3 = config.*refs.weapon_3,
        .weapon_4 = config.*refs.weapon_4,
        .grenade_chassis = config.*refs.grenade_chassis,
        .grenade_payload = config.*refs.grenade_payload,
        .arm_item = config.*refs.arm_item,
        .arm_weapon = config.*refs.arm_weapon,
    });
}

void loadoutToConfig(GameConfig& config, int i, std::string_view name, Loadout const& loadout) {
    LoadoutFieldRefs const refs = loadoutFieldRefs(i);
    LoadoutTokens tokens = loadoutTokens(loadout);
    config.*refs.name = std::string(name);
    config.*refs.suit = std::move(tokens.suit);
    config.*refs.melee = std::move(tokens.melee);
    config.*refs.weapon_1 = std::move(tokens.weapon_1);
    config.*refs.weapon_2 = std::move(tokens.weapon_2);
    config.*refs.weapon_3 = std::move(tokens.weapon_3);
    config.*refs.weapon_4 = std::move(tokens.weapon_4);
    config.*refs.grenade_chassis = std::move(tokens.grenade_chassis);
    config.*refs.grenade_payload = std::move(tokens.grenade_payload);
    config.*refs.arm_item = std::move(tokens.arm_item);
    config.*refs.arm_weapon = std::move(tokens.arm_weapon);
}

std::string loadoutName(GameConfig const& config, int i) {
    LoadoutFieldRefs const refs = loadoutFieldRefs(i);
    std::string const& name = config.*refs.name;
    if (!name.empty()) return name;
    return "Loadout " + std::to_string(i);
}

}  // namespace unbound::app
