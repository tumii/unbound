#include "src/unbound/physics/loadout_stats.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/grenade.hpp"
#include "src/unbound/physics/melee_table.hpp"
#include "src/unbound/physics/projectile_properties.hpp"
#include "src/unbound/physics/shock.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/weapon_rating.hpp"
#include "src/unbound/physics/weapon_table.hpp"

namespace unbound {

namespace {

std::string capitalized(std::string_view token) {
    std::string out(token);
    if (!out.empty()) out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    return out;
}

// One decimal place, trimmed to a bare integer when exact (e.g. "1" not "1.0") -- k_overcharge_ns
// is a whole number of seconds today, and meleeStatLines reads more naturally without a trailing
// ".0" while still tolerating a future fractional retune.
std::string formatSecondsTrimmed(double seconds) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.1f", seconds);
    std::string text(buf);
    if (text.size() >= 2 && text[text.size() - 1] == '0' && text[text.size() - 2] == '.') {
        text.resize(text.size() - 2);
    }
    return text;
}

double overchargeSeconds() { return static_cast<double>(toNanos(k_overcharge_ns)) * 1e-9; }

std::size_t classRank(weapon::WeaponCategoryType category) { return capacityPipCount(category); }

}  // namespace

std::vector<CapacityPipRow> capacityPipRows(Loadout const& loadout) {
    SuitCapacity const cap = suitCapacity(loadout.suit);
    std::vector<CapacityPipRow> rows;
    auto add_rows = [&rows](weapon::WeaponCategoryType category, std::uint8_t count) {
        for (std::uint8_t i = 0; i < count; ++i) {
            rows.push_back(CapacityPipRow{category, capacityPipCount(category), 0, std::nullopt});
        }
    };
    add_rows(weapon::WeaponCategoryType::k_side_arm, cap.sidearm);
    add_rows(weapon::WeaponCategoryType::k_small, cap.small);
    add_rows(weapon::WeaponCategoryType::k_medium, cap.medium);
    add_rows(weapon::WeaponCategoryType::k_large, cap.large);

    std::vector<InventorySlot> carried;
    for (InventorySlot slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                               InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        weapon::WeaponType const w = loadout.weapons[static_cast<std::size_t>(slot)];
        if (w == weapon::WeaponType::k_none ||
            weapon::describe(w).category == weapon::WeaponCategoryType::k_melee)
            continue;
        carried.push_back(slot);
    }
    std::stable_sort(carried.begin(), carried.end(), [&loadout](InventorySlot a, InventorySlot b) {
        return classRank(weapon::describe(loadout.weapons[static_cast<std::size_t>(a)]).category) >
               classRank(weapon::describe(loadout.weapons[static_cast<std::size_t>(b)]).category);
    });
    for (InventorySlot slot : carried) {
        weapon::WeaponCategoryType const own =
            weapon::describe(loadout.weapons[static_cast<std::size_t>(slot)]).category;
        for (CapacityPipRow& row : rows) {
            if (row.position || classRank(row.category) < classRank(own)) continue;
            row.position = slot;
            row.filled = capacityPipCount(own);
            break;
        }
    }
    return rows;
}

std::string grenadeChassisDescription(weapon::ImpactBehavior chassis) {
    switch (chassis) {
        case weapon::ImpactBehavior::k_impact:
            return "Impact: explodes on its first contact with a surface or a player.";
        case weapon::ImpactBehavior::k_bouncy:
            return "Bouncy: bounces off surfaces at first, then explodes on its next contact, when "
                   "a player comes close, or when its fuse runs out.";
        case weapon::ImpactBehavior::k_sticky:
            return "Sticky: sticks to the first surface it hits and explodes shortly after.";
        case weapon::ImpactBehavior::k_hover:
            return "Mine: thrown; stops and hovers where it comes to rest (also mid-air), arms "
                   "after a moment and explodes when anyone comes close, friend or foe.";
        case weapon::ImpactBehavior::k_placed:
            return "Ground mine: placed within the arm's reach instead of thrown; arms after a "
                   "moment and explodes when anyone comes close, friend or foe.";
        default:
            break;  // no grenade has any other behavior
    }
    return {};
}

std::string grenadePayloadDescription(weapon::PayloadType payload) {
    switch (payload) {
        case weapon::PayloadType::k_explosive:
            return "Explosive: pure damage.";
        case weapon::PayloadType::k_impulse:
            return "Impulse: half damage, stronger knockback; a direct hit knocks a carried flag "
                   "away.";
        case weapon::PayloadType::k_shock:
            return "Shock: damage equal to " + std::to_string(k_shock_damage_percent_of_energy) +
                   " % of the target's current energy; overcharges it for " +
                   formatSecondsTrimmed(overchargeSeconds()) +
                   " s (no energy regen, arm disabled); a direct hit drops a carried flag.";
        default:
            break;  // no arm grenade carries any other payload
    }
    return {};
}

WeaponStats weaponStats(weapon::WeaponType t) {
    weapon::WeaponDescription const& spec = weapon::describe(t);
    WeaponStats stats;
    stats.type = t;
    stats.name = spec.display_name;
    stats.category = spec.category;
    stats.profile = spec.firing.profile;
    stats.dps = nominalDps(t);
    stats.shot_damage = nominalShotDamage(t);
    stats.shots_per_second = spec.cooldown == 0 * ns
                                 ? 0.0
                                 : static_cast<double>(spec.firing.pellets) * 1e9 /
                                       static_cast<double>(toNanos(spec.cooldown));
    stats.muzzle_speed_kph = launchSpeedMmPerSecond(spec.type) * 3.6 / 1000.0;
    ProjectileYieldProperties const yield = yieldPropertiesForWeapon(spec.type);
    stats.splash_radius_m =
        yield.has_explosion ? yield.explosion_radius_mm.numerical_value_in(mm) / 1000.0 : 0.0;
    stats.magazine = magazineRounds(spec.type);
    stats.magazine_reload_s = magazineRounds(spec.type) > 0
                                  ? static_cast<double>(toNanos(magazineReload(spec.type))) * 1e-9
                                  : 0.0;
    stats.arm_only = weapon::isArmOnly(spec.type);
    return stats;
}

LoadoutStats loadoutStats(Loadout const& loadout) {
    LoadoutStats stats;
    switch (loadout.suit) {
        case SuitType::k_light:
            stats.suit_name = LightSuit::name();
            stats.mass_kg = LightSuit::mass().numerical_value_in(kg);
            stats.armor_max = LightSuit::armorMax();
            stats.energy_max = LightSuit::energyMax();
            stats.energy_regen_per_s = LightSuit::energyRegenPerSecond();
            stats.thruster_count = LightSuit::thrusterCount();
            stats.dash_energy_cost = LightSuit::dashEnergyCost();
            break;
        case SuitType::k_medium:
            stats.suit_name = MediumSuit::name();
            stats.mass_kg = MediumSuit::mass().numerical_value_in(kg);
            stats.armor_max = MediumSuit::armorMax();
            stats.energy_max = MediumSuit::energyMax();
            stats.energy_regen_per_s = MediumSuit::energyRegenPerSecond();
            stats.thruster_count = MediumSuit::thrusterCount();
            stats.dash_energy_cost = MediumSuit::dashEnergyCost();
            break;
        case SuitType::k_heavy:
            stats.suit_name = HeavySuit::name();
            stats.mass_kg = HeavySuit::mass().numerical_value_in(kg);
            stats.armor_max = HeavySuit::armorMax();
            stats.energy_max = HeavySuit::energyMax();
            stats.energy_regen_per_s = HeavySuit::energyRegenPerSecond();
            stats.thruster_count = HeavySuit::thrusterCount();
            stats.dash_energy_cost = HeavySuit::dashEnergyCost();
            break;
    }
    stats.shield_max = k_shield_max_hitpoints;
    stats.weapon_slot_count = suitWeaponSlotCount(loadout.suit);

    stats.capacity_rows = capacityPipRows(loadout);

    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        weapon::WeaponType const w = loadout.weapons[i];
        // the arm slot is a weapon only while the arm fires it (a thrown/placed item has no stats)
        bool const arm_item_slot = i == static_cast<std::size_t>(InventorySlot::k_arm) &&
                                   armItem(loadout) != ArmItem::k_weapon;
        stats.weapons[i] = (arm_item_slot || weapon::describe(w).firing.pellets == 0)
                               ? std::nullopt
                               : std::optional<WeaponStats>(weaponStats(w));
    }

    stats.arm_capacity = armCapacity(loadout.suit, armItem(loadout));
    stats.arm_can_handle_flag = armCanHandleFlag(armItem(loadout));
    weapon::WeaponType const arm_weapon = armWeapon(loadout);
    std::string arm_body;
    if (armItem(loadout) == ArmItem::k_protector_turret) {
        arm_body = std::to_string(stats.arm_capacity) + " x Protector turret";
    } else if (armItem(loadout) == ArmItem::k_weapon &&
               arm_weapon == weapon::WeaponType::k_railgun) {
        arm_body = std::to_string(stats.arm_capacity) + " shots \xC2\xB7 Railgun";
    } else if (armItem(loadout) == ArmItem::k_weapon) {
        arm_body = std::string(weapon::describe(arm_weapon).display_name);
    } else if (armItem(loadout) == ArmItem::k_grapple) {
        arm_body = std::to_string(stats.arm_capacity) + " x Grapple";
    } else {
        arm_body = std::to_string(stats.arm_capacity) + " x " +
                   capitalized(weapon::name(grenadeSpec(loadout).chassis)) + " " +
                   capitalized(weapon::name(grenadeSpec(loadout).payload));
    }
    stats.arm_line = "Arm: " + arm_body;
    return stats;
}

std::vector<std::string> meleeStatLines(weapon::WeaponType t) {
    weapon::Melee const& spec = meleeOf(t);
    if (!meleeIsShock(t)) return {};
    double const overcharge_s = overchargeSeconds();
    return {
        std::string(weapon::describe(t).display_name),
        "Energy cost " + std::to_string(spec.energy_cost),
        "Hit: " + std::to_string(k_shock_damage_percent_of_energy) +
            " % of target energy, overcharge " + formatSecondsTrimmed(overcharge_s) + " s",
    };
}

}  // namespace unbound
