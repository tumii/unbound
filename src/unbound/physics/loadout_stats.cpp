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

std::size_t classRank(SlotCategory category) { return capacityPipCount(category); }

}  // namespace

std::vector<CapacityPipRow> capacityPipRows(Loadout const& loadout) {
    SuitCapacity const cap = suitCapacity(loadout.suit);
    std::vector<CapacityPipRow> rows;
    auto add_rows = [&rows](SlotCategory category, std::uint8_t count) {
        for (std::uint8_t i = 0; i < count; ++i) {
            rows.push_back(CapacityPipRow{category, capacityPipCount(category), 0, std::nullopt});
        }
    };
    add_rows(SlotCategory::k_sidearm, cap.sidearm);
    add_rows(SlotCategory::k_small, cap.small);
    add_rows(SlotCategory::k_medium, cap.medium);
    add_rows(SlotCategory::k_large, cap.large);

    std::vector<InventorySlot> carried;
    for (InventorySlot slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                               InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        WeaponType const w = loadout.weapons[static_cast<std::size_t>(slot)];
        if (w == WeaponType::k_none || weaponSpec(w).slot == SlotCategory::k_melee) continue;
        carried.push_back(slot);
    }
    std::stable_sort(carried.begin(), carried.end(), [&loadout](InventorySlot a, InventorySlot b) {
        return classRank(weaponSpec(loadout.weapons[static_cast<std::size_t>(a)]).slot) >
               classRank(weaponSpec(loadout.weapons[static_cast<std::size_t>(b)]).slot);
    });
    for (InventorySlot slot : carried) {
        SlotCategory const own = weaponSpec(loadout.weapons[static_cast<std::size_t>(slot)]).slot;
        for (CapacityPipRow& row : rows) {
            if (row.position || classRank(row.category) < classRank(own)) continue;
            row.position = slot;
            row.filled = capacityPipCount(own);
            break;
        }
    }
    return rows;
}

std::string grenadeChassisDescription(GrenadeChassis chassis) {
    switch (chassis) {
        case GrenadeChassis::k_impact:
            return "Impact: explodes on its first contact with a surface or a player.";
        case GrenadeChassis::k_bouncy:
            return "Bouncy: bounces off surfaces at first, then explodes on its next contact, when "
                   "a player comes close, or when its fuse runs out.";
        case GrenadeChassis::k_sticky:
            return "Sticky: sticks to the first surface it hits and explodes shortly after.";
        case GrenadeChassis::k_mine:
            return "Mine: thrown; stops and hovers where it comes to rest (also mid-air), arms "
                   "after a moment and explodes when anyone comes close, friend or foe.";
        case GrenadeChassis::k_ground_mine:
            return "Ground mine: placed within the arm's reach instead of thrown; arms after a "
                   "moment and explodes when anyone comes close, friend or foe.";
    }
    return {};
}

std::string grenadePayloadDescription(GrenadePayload payload) {
    switch (payload) {
        case GrenadePayload::k_explosive:
            return "Explosive: pure damage.";
        case GrenadePayload::k_kinetic:
            return "Kinetic: half damage, stronger knockback; a direct hit knocks a carried flag "
                   "away.";
        case GrenadePayload::k_shock:
            return "Shock: damage equal to " + std::to_string(k_shock_damage_percent_of_energy) +
                   " % of the target's current energy; overcharges it for " +
                   formatSecondsTrimmed(overchargeSeconds()) +
                   " s (no energy regen, arm disabled); a direct hit drops a carried flag.";
    }
    return {};
}

WeaponStats weaponStats(WeaponType t) {
    WeaponSpec const& spec = weaponSpec(t);
    WeaponStats stats;
    stats.type = t;
    stats.name = spec.name;
    stats.category = spec.slot;
    stats.profile = spec.profile;
    stats.dps = nominalDps(t);
    stats.shot_damage = nominalShotDamage(t);
    stats.shots_per_second = spec.fire_cooldown == 0 * ns
                                 ? 0.0
                                 : static_cast<double>(spec.pellets) * 1e9 /
                                       static_cast<double>(toNanos(spec.fire_cooldown));
    stats.muzzle_speed_kph = spec.launch_speed_mm_per_second * 3.6 / 1000.0;
    ProjectileYieldProperties const& yield = yieldPropertiesForProjectile(spec.kind);
    stats.splash_radius_m =
        yield.has_explosion ? yield.explosion_radius_mm.numerical_value_in(mm) / 1000.0 : 0.0;
    stats.magazine = spec.magazine;
    stats.magazine_reload_s =
        spec.magazine > 0 ? static_cast<double>(toNanos(spec.magazine_reload)) * 1e-9 : 0.0;
    stats.arm_only = spec.arm_only;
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

    SuitCapacity const cap = suitCapacity(loadout.suit);
    // Tally each of the four numbered positions' weapon by its own class:
    // used[0] sidearm, used[1] small, used[2] medium, used[3] large.
    std::array<std::uint8_t, 4> used{};
    std::size_t const first = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    std::size_t const last = static_cast<std::size_t>(InventorySlot::k_weapon_4);
    for (std::size_t i = first; i <= last; ++i) {
        WeaponType const w = loadout.weapons[i];
        if (w == WeaponType::k_none) continue;
        switch (weaponSpec(w).slot) {
            case SlotCategory::k_sidearm:
                ++used[0];
                break;
            case SlotCategory::k_small:
                ++used[1];
                break;
            case SlotCategory::k_medium:
                ++used[2];
                break;
            case SlotCategory::k_large:
                ++used[3];
                break;
            case SlotCategory::k_melee:
                // A melee-category weapon in a numbered position never happens for a valid
                // loadout row.
                break;
        }
    }
    stats.class_counts = {
        ClassCount{SlotCategory::k_sidearm, used[0], cap.sidearm},
        ClassCount{SlotCategory::k_small, used[1], cap.small},
        ClassCount{SlotCategory::k_medium, used[2], cap.medium},
        ClassCount{SlotCategory::k_large, used[3], cap.large},
    };

    stats.capacity_rows = capacityPipRows(loadout);

    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        WeaponType const w = loadout.weapons[i];
        stats.weapons[i] =
            weaponSpec(w).pellets == 0 ? std::nullopt : std::optional<WeaponStats>(weaponStats(w));
    }

    stats.arm_capacity = armCapacity(loadout.suit, loadout.arm_item);
    stats.arm_can_handle_flag = armCanHandleFlag(loadout.arm_item);
    WeaponType const arm_weapon = loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)];
    std::string arm_body;
    if (loadout.arm_item == ArmItem::k_protector_turret) {
        arm_body = std::to_string(stats.arm_capacity) + " x Protector turret";
    } else if (loadout.arm_item == ArmItem::k_weapon && arm_weapon == WeaponType::k_railgun) {
        arm_body = std::to_string(stats.arm_capacity) + " shots \xC2\xB7 Railgun";
    } else if (loadout.arm_item == ArmItem::k_weapon) {
        arm_body = std::string(weaponSpec(arm_weapon).name);
    } else if (loadout.arm_item == ArmItem::k_grapple) {
        arm_body = std::to_string(stats.arm_capacity) + " x Grapple";
    } else {
        arm_body = std::to_string(stats.arm_capacity) + " x " +
                   capitalized(grenadeChassisToken(loadout.grenade.chassis)) + " " +
                   capitalized(grenadePayloadToken(loadout.grenade.payload));
    }
    stats.arm_line = "Arm: " + arm_body;
    return stats;
}

std::vector<std::string> meleeStatLines(WeaponType t) {
    MeleeSpec const& spec = meleeSpec(t);
    if (!spec.shock) return {};
    double const overcharge_s = overchargeSeconds();
    return {
        std::string(weaponSpec(t).name),
        "Energy cost " + std::to_string(spec.energy_cost),
        "Hit: " + std::to_string(k_shock_damage_percent_of_energy) +
            " % of target energy, overcharge " + formatSecondsTrimmed(overcharge_s) + " s",
    };
}

}  // namespace unbound
