#include "src/unbound/app/loadout_config.hpp"

#include <array>
#include <cstddef>
#include <vector>

#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_table.hpp"

namespace unbound::app {

namespace {

struct LoadoutFieldRefs {
    std::string GameConfig::* name;
    std::string GameConfig::* suit;
    std::string GameConfig::* sidearm;
    std::string GameConfig::* small;
    std::string GameConfig::* medium;
    std::string GameConfig::* large;
};

/// \brief The i-th (1-based) loadout's GameConfig member pointers.
/// \pre `1 <= i && i <= 9`; an out-of-range `i` falls back to loadout 1's fields.
constexpr LoadoutFieldRefs loadoutFieldRefs(int i) {
    switch (i) {
        case 1:
            return {&GameConfig::loadout_1_name,    &GameConfig::loadout_1_suit,
                    &GameConfig::loadout_1_sidearm, &GameConfig::loadout_1_small,
                    &GameConfig::loadout_1_medium,  &GameConfig::loadout_1_large};
        case 2:
            return {&GameConfig::loadout_2_name,    &GameConfig::loadout_2_suit,
                    &GameConfig::loadout_2_sidearm, &GameConfig::loadout_2_small,
                    &GameConfig::loadout_2_medium,  &GameConfig::loadout_2_large};
        case 3:
            return {&GameConfig::loadout_3_name,    &GameConfig::loadout_3_suit,
                    &GameConfig::loadout_3_sidearm, &GameConfig::loadout_3_small,
                    &GameConfig::loadout_3_medium,  &GameConfig::loadout_3_large};
        case 4:
            return {&GameConfig::loadout_4_name,    &GameConfig::loadout_4_suit,
                    &GameConfig::loadout_4_sidearm, &GameConfig::loadout_4_small,
                    &GameConfig::loadout_4_medium,  &GameConfig::loadout_4_large};
        case 5:
            return {&GameConfig::loadout_5_name,    &GameConfig::loadout_5_suit,
                    &GameConfig::loadout_5_sidearm, &GameConfig::loadout_5_small,
                    &GameConfig::loadout_5_medium,  &GameConfig::loadout_5_large};
        case 6:
            return {&GameConfig::loadout_6_name,    &GameConfig::loadout_6_suit,
                    &GameConfig::loadout_6_sidearm, &GameConfig::loadout_6_small,
                    &GameConfig::loadout_6_medium,  &GameConfig::loadout_6_large};
        case 7:
            return {&GameConfig::loadout_7_name,    &GameConfig::loadout_7_suit,
                    &GameConfig::loadout_7_sidearm, &GameConfig::loadout_7_small,
                    &GameConfig::loadout_7_medium,  &GameConfig::loadout_7_large};
        case 8:
            return {&GameConfig::loadout_8_name,    &GameConfig::loadout_8_suit,
                    &GameConfig::loadout_8_sidearm, &GameConfig::loadout_8_small,
                    &GameConfig::loadout_8_medium,  &GameConfig::loadout_8_large};
        case 9:
            return {&GameConfig::loadout_9_name,    &GameConfig::loadout_9_suit,
                    &GameConfig::loadout_9_sidearm, &GameConfig::loadout_9_small,
                    &GameConfig::loadout_9_medium,  &GameConfig::loadout_9_large};
        default:
            return {&GameConfig::loadout_1_name,    &GameConfig::loadout_1_suit,
                    &GameConfig::loadout_1_sidearm, &GameConfig::loadout_1_small,
                    &GameConfig::loadout_1_medium,  &GameConfig::loadout_1_large};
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

std::string weaponConfigName(WeaponType weapon) {
    if (weapon == WeaponType::k_none) return "none";
    return std::string(weaponSpec(weapon).name);
}

WeaponType weaponFromConfigName(std::string_view name) {
    if (name == "none") return WeaponType::k_none;
    for (WeaponSpec const& row : k_weapon_table) {
        if (row.name == name) return row.type;
    }
    return WeaponType::k_none;
}

// The four config-facing weapon slots (melee is not a field) paired with the config key suffix
// installLoadoutChoices writes into, in the order Loadout::weapons indexes them.
constexpr std::array<InventorySlot, 4> k_weapon_slots = {
    InventorySlot::k_sidearm, InventorySlot::k_small, InventorySlot::k_medium,
    InventorySlot::k_large};
constexpr std::array<char const*, 4> k_weapon_slot_suffixes = {"_sidearm", "_small", "_medium",
                                                               "_large"};

}  // namespace

void installLoadoutChoices() {
    std::vector<std::string_view> const suit_choices = {"light", "medium", "heavy"};
    for (int i = 1; i <= 9; ++i) {
        setEnumFieldChoices("loadout_" + std::to_string(i) + "_suit", suit_choices);
    }
    for (std::size_t s = 0; s < k_weapon_slots.size(); ++s) {
        std::vector<std::string_view> choices = {"none"};
        for (WeaponSpec const& row : k_weapon_table) {
            if (row.type == WeaponType::k_melee || row.type == WeaponType::k_arm_throw ||
                row.type == WeaponType::k_none) {
                continue;
            }
            if (weaponCategoryFitsInventoryCategory(row.slot, categoryOfSlot(k_weapon_slots[s]))) {
                choices.push_back(row.name);
            }
        }
        for (int i = 1; i <= 9; ++i) {
            setEnumFieldChoices("loadout_" + std::to_string(i) + k_weapon_slot_suffixes[s],
                                choices);
        }
    }
}

Loadout loadoutFromConfig(GameConfig const& config, int i) {
    LoadoutFieldRefs const refs = loadoutFieldRefs(i);
    Loadout loadout;
    loadout.suit = suitFromConfigName(config.*refs.suit);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_melee;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_sidearm)] =
        weaponFromConfigName(config.*refs.sidearm);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_small)] =
        weaponFromConfigName(config.*refs.small);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_medium)] =
        weaponFromConfigName(config.*refs.medium);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_large)] =
        weaponFromConfigName(config.*refs.large);
    return sanitizeLoadout(loadout);
}

void loadoutToConfig(GameConfig& config, int i, std::string_view name, Loadout const& loadout) {
    LoadoutFieldRefs const refs = loadoutFieldRefs(i);
    config.*refs.name = std::string(name);
    config.*refs.suit = std::string(suitConfigName(loadout.suit));
    config.*refs.sidearm =
        weaponConfigName(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_sidearm)]);
    config.*refs.small =
        weaponConfigName(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_small)]);
    config.*refs.medium =
        weaponConfigName(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_medium)]);
    config.*refs.large =
        weaponConfigName(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_large)]);
}

std::string loadoutName(GameConfig const& config, int i) {
    LoadoutFieldRefs const refs = loadoutFieldRefs(i);
    std::string const& name = config.*refs.name;
    if (!name.empty()) return name;
    return "Loadout " + std::to_string(i);
}

}  // namespace unbound::app
