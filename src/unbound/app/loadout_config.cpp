#include "src/unbound/app/loadout_config.hpp"

#include <array>
#include <cstddef>
#include <vector>

#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/physics/grenade.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/weapon_table.hpp"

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

std::string_view suitConfigName(SuitType suit) {
    switch (suit) {
        case SuitType::k_light:
            return "light";
        case SuitType::k_medium:
            return "medium";
        case SuitType::k_heavy:
            return "heavy";
    }
    return "light";
}

SuitType suitFromConfigName(std::string_view name) {
    if (name == "medium") return SuitType::k_medium;
    if (name == "heavy") return SuitType::k_heavy;
    return SuitType::k_light;
}

std::string weaponConfigName(WeaponType weapon) { return std::string(weaponConfigToken(weapon)); }

// The four config-facing numbered weapon positions paired with the config key suffix
// installLoadoutChoices writes into, in the order Loadout::weapons indexes them.
// PLAN-loadout-free-slots: a position carries no size of its own, so every position offers the
// SAME choice list (every non-melee table row) -- filtering by what actually fits happens in the
// loadout screen (weaponFitsLoadout) and nowhere in this schema.
constexpr std::array<InventorySlot, 4> k_weapon_slots = {
    InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3,
    InventorySlot::k_weapon_4};
constexpr std::array<char const*, 4> k_weapon_slot_suffixes = {"_weapon_1", "_weapon_2",
                                                               "_weapon_3", "_weapon_4"};

}  // namespace

void installLoadoutChoices() {
    std::vector<std::string_view> const suit_choices = {"light", "medium", "heavy"};
    for (int i = 1; i <= 9; ++i) {
        setEnumFieldChoices("loadout_" + std::to_string(i) + "_suit", suit_choices);
    }
    // PLAN-night8-shock-lance: the melee slot's own choice list -- every row whose own catalogue
    // category IS melee, EXCLUDING `k_arm_throw`/`k_none` (both also carry the neutral
    // `SlotCategory::k_melee` filler value on their own row, without being real melee-slot
    // occupants -- see their own rows' comments in weapon_table.hpp), no "none" entry (the melee
    // slot may never sit empty).
    std::vector<std::string_view> melee_choices;
    for (WeaponSpec const& row : k_weapon_table) {
        if (row.slot != SlotCategory::k_melee) continue;
        if (row.type == WeaponType::k_arm_throw || row.type == WeaponType::k_none) continue;
        melee_choices.push_back(weaponConfigToken(row.type));
    }
    for (int i = 1; i <= 9; ++i) {
        setEnumFieldChoices("loadout_" + std::to_string(i) + "_melee", melee_choices);
    }
    std::vector<std::string_view> position_choices = {"none"};
    for (WeaponSpec const& row : k_weapon_table) {
        if (row.slot == SlotCategory::k_melee || row.type == WeaponType::k_arm_throw ||
            row.type == WeaponType::k_none) {
            continue;
        }
        position_choices.push_back(weaponConfigToken(row.type));
    }
    for (char const* suffix : k_weapon_slot_suffixes) {
        for (int i = 1; i <= 9; ++i) {
            setEnumFieldChoices("loadout_" + std::to_string(i) + suffix, position_choices);
        }
    }
    // The arm weapon (PLAN-arm-alternatives): the arm slot has no suit dependency
    // (suitHasSlot(suit, k_arm) is true for every suit) and its own fixed capacity (sidearm or
    // small category, or an arm_only row like the railgun) -- unchanged by PLAN-loadout-free-
    // slots, which only touches the four numbered positions above.
    std::vector<std::string_view> arm_weapon_choices = {"none"};
    for (WeaponSpec const& row : k_weapon_table) {
        if (row.slot == SlotCategory::k_melee || row.type == WeaponType::k_arm_throw ||
            row.type == WeaponType::k_none) {
            continue;
        }
        if (row.arm_only || row.slot == SlotCategory::k_sidearm ||
            row.slot == SlotCategory::k_small) {
            arm_weapon_choices.push_back(weaponConfigToken(row.type));
        }
    }
    for (int i = 1; i <= 9; ++i) {
        setEnumFieldChoices("loadout_" + std::to_string(i) + "_arm_weapon", arm_weapon_choices);
    }
}

Loadout loadoutFromConfig(GameConfig const& config, int i) {
    LoadoutFieldRefs const refs = loadoutFieldRefs(i);
    Loadout loadout;
    loadout.suit = suitFromConfigName(config.*refs.suit);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weaponFromConfigToken(config.*refs.melee);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weaponFromConfigToken(config.*refs.weapon_1);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weaponFromConfigToken(config.*refs.weapon_2);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weaponFromConfigToken(config.*refs.weapon_3);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weaponFromConfigToken(config.*refs.weapon_4);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weaponFromConfigToken(config.*refs.arm_weapon);
    loadout.grenade.chassis = grenadeChassisFromToken(config.*refs.grenade_chassis);
    loadout.grenade.payload = grenadePayloadFromToken(config.*refs.grenade_payload);
    loadout.arm_item = armItemFromToken(config.*refs.arm_item);
    return sanitizeLoadout(loadout);
}

void loadoutToConfig(GameConfig& config, int i, std::string_view name, Loadout const& loadout) {
    LoadoutFieldRefs const refs = loadoutFieldRefs(i);
    config.*refs.name = std::string(name);
    config.*refs.suit = std::string(suitConfigName(loadout.suit));
    config.*refs.melee =
        weaponConfigName(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)]);
    config.*refs.weapon_1 =
        weaponConfigName(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)]);
    config.*refs.weapon_2 =
        weaponConfigName(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)]);
    config.*refs.weapon_3 =
        weaponConfigName(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)]);
    config.*refs.weapon_4 =
        weaponConfigName(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)]);
    config.*refs.grenade_chassis = std::string(grenadeChassisToken(loadout.grenade.chassis));
    config.*refs.grenade_payload = std::string(grenadePayloadToken(loadout.grenade.payload));
    config.*refs.arm_item = std::string(armItemToken(loadout.arm_item));
    config.*refs.arm_weapon =
        weaponConfigName(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)]);
}

std::string loadoutName(GameConfig const& config, int i) {
    LoadoutFieldRefs const refs = loadoutFieldRefs(i);
    std::string const& name = config.*refs.name;
    if (!name.empty()) return name;
    return "Loadout " + std::to_string(i);
}

}  // namespace unbound::app
