#include "src/unbound/app/loadout_stats.hpp"

#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/physics/grenade.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/weapon_table.hpp"

namespace unbound::app {

namespace {

double dpsEstimate(WeaponSpec const& spec) {
    if (spec.pellets == 0 || spec.fire_cooldown == 0 * ns) return 0.0;
    double const cooldown_ns = static_cast<double>(toNanos(spec.fire_cooldown));
    return (static_cast<double>(spec.damage_percent) / 100.0) * static_cast<double>(spec.pellets) *
           (1e9 / cooldown_ns);
}

std::string capitalized(std::string_view token) {
    std::string out(token);
    if (!out.empty()) out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    return out;
}

}  // namespace

LoadoutStats loadoutStats(Loadout const& loadout) {
    LoadoutStats stats;
    switch (loadout.suit) {
        case SuitType::k_light:
            stats.suit_name = LightSuit::name();
            stats.mass_kg = LightSuit::mass().numerical_value_in(kg);
            stats.energy_max = LightSuit::energyMax();
            stats.armor_max = LightSuit::armorMax();
            break;
        case SuitType::k_medium:
            stats.suit_name = MediumSuit::name();
            stats.mass_kg = MediumSuit::mass().numerical_value_in(kg);
            stats.energy_max = MediumSuit::energyMax();
            stats.armor_max = MediumSuit::armorMax();
            break;
        case SuitType::k_heavy:
            stats.suit_name = HeavySuit::name();
            stats.mass_kg = HeavySuit::mass().numerical_value_in(kg);
            stats.energy_max = HeavySuit::energyMax();
            stats.armor_max = HeavySuit::armorMax();
            break;
    }
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        WeaponType const w = loadout.weapons[i];
        if (w == WeaponType::k_none) {
            stats.weapon_names[i] = "";
            stats.dps_estimate[i] = 0.0;
            continue;
        }
        WeaponSpec const& spec = weaponSpec(w);
        stats.weapon_names[i] = std::string(spec.name);
        stats.dps_estimate[i] = dpsEstimate(spec);
    }
    stats.grenade_count = armCapacity(loadout.suit, loadout.arm_item);
    stats.grenade_line = loadout.arm_item == ArmItem::k_protector_turret
                             ? std::to_string(stats.grenade_count) + " x Protector turret"
                             : std::to_string(stats.grenade_count) + " x " +
                                   capitalized(grenadeChassisToken(loadout.grenade.chassis)) + " " +
                                   capitalized(grenadePayloadToken(loadout.grenade.payload));
    return stats;
}

}  // namespace unbound::app
