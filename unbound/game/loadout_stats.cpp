/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/loadout_stats.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/buckler.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/rubber_patch.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/game/shock.hpp"
#include "unbound/game/speed_lance.hpp"
#include "unbound/game/weapon_rating.hpp"
#include "unbound/game/weapon_ttk.hpp"

namespace unbound {
inline namespace game {

namespace {

/// \brief `token` with its first letter upper-cased and every '_' turned into a space
///   ("ground_mine" -> "Ground mine").
std::string capitalized(std::string_view token) {
    std::string out(token);
    std::ranges::replace(out, '_', ' ');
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

/// \brief `k_overcharge_ns` in seconds.
double overchargeSeconds() { return static_cast<double>(toNanos(k_overcharge_ns)) * 1e-9; }

/// \brief `impulse` in N·s rounded to a whole number (`std::llround`), without its unit.
std::string roundedNewtonSeconds(MomentumF64 impulse) {
    return std::to_string(std::llround(impulse.numerical_value_in(kg * m / s)));
}

}  // namespace

std::vector<CapacityPipRow> capacityPipRows(Loadout const& loadout) {
    suit::WeaponCapacity const& cap = suit::describe(loadout.suit).capacity;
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
        return capacityPipCount(
                   weapon::describe(loadout.weapons[static_cast<std::size_t>(a)]).category) >
               capacityPipCount(
                   weapon::describe(loadout.weapons[static_cast<std::size_t>(b)]).category);
    });
    for (InventorySlot slot : carried) {
        weapon::WeaponCategoryType const own =
            weapon::describe(loadout.weapons[static_cast<std::size_t>(slot)]).category;
        for (CapacityPipRow& row : rows) {
            if (row.position || capacityPipCount(row.category) < capacityPipCount(own)) continue;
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
            return "Impulse: pure push, no yield; less damage than explosive, stronger knockback; "
                   "a "
                   "direct hit knocks a carried flag away.";
        case weapon::PayloadType::k_shock:
            return "Shock: damage equal to " + std::to_string(k_shock_damage_percent_of_energy) +
                   " % of the target's current energy; overcharges it for " +
                   formatSecondsTrimmed(overchargeSeconds()) +
                   " s (no energy regen, arm disabled); a direct hit drops a carried flag.";
        case weapon::PayloadType::k_rubber:
            return "Rubber: no damage or push; for " +
                   formatSecondsTrimmed(static_cast<double>(toNanos(k_rubber_patch_lifetime_ns)) *
                                        1e-9) +
                   " s every surface within its splash that faces the burst returns a bounce at "
                   "full speed and deals no landing damage.";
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
    stats.dps = sustainedDps(t);
    stats.splash_dps = sustainedSplashDps(t);
    if (t == weapon::WeaponType::k_railgun) {
        for (std::size_t i = 0; i < suit::k_suits.size(); ++i) {
            stats.hits_to_kill[i] = hitsToKill(t, suit::k_suits[i].type);
        }
        stats.pouch_refill_s = static_cast<double>(toNanos(armReloadNs(ArmItem::k_weapon))) * 1e-9;
    }
    stats.shot_damage = nominalShotDamage(t);
    stats.knockback_ns = nominalShotImpulse(t).numerical_value_in(kg * m / s);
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
    suit::SuitDescription const& row = suit::describe(loadout.suit);
    stats.suit_name = row.display_name;
    stats.mass_kg = row.mass.numerical_value_in(kg);
    stats.armor_max = row.armor;
    stats.energy_max = row.energy;
    stats.energy_regen_per_s = row.energy_regen_per_second;
    stats.thruster_count = row.thruster_count;
    stats.dash_energy_cost = row.dash_energy_cost;
    stats.shield_max = k_shield_max_hitpoints;
    stats.weapon_slot_count = suit::weaponPositionCount(loadout.suit);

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
    } else if (armItem(loadout) == ArmItem::k_marker_turret) {
        arm_body = std::to_string(stats.arm_capacity) + " x Marker turret";
    } else if (armItem(loadout) == ArmItem::k_weapon &&
               arm_weapon == weapon::WeaponType::k_railgun) {
        arm_body = std::to_string(stats.arm_capacity) + " shots \xC2\xB7 Railgun";
    } else if (armItem(loadout) == ArmItem::k_weapon) {
        arm_body = std::string(weapon::describe(arm_weapon).display_name);
    } else if (armItem(loadout) == ArmItem::k_grapple) {
        arm_body = std::to_string(stats.arm_capacity) + " x Grapple";
    } else {
        arm_body = std::to_string(stats.arm_capacity) + " x " +
                   capitalized(weapon::name(weapon::behavior(arm_weapon))) + " " +
                   capitalized(weapon::name(weapon::payload(arm_weapon)));
    }
    stats.arm_line = "Arm: " + arm_body;
    return stats;
}

std::vector<std::string> meleeStatLines(weapon::WeaponType t) {
    weapon::Melee const& spec = meleeOf(t);
    if (t == weapon::WeaponType::k_buckler) {
        return {
            std::string(weapon::describe(t).display_name),
            "frontal block " + std::to_string(k_buckler_energy_per_hitpoint) + " energy per hp",
            "drain " + std::to_string(k_buckler_drain_per_second) + " energy/s, no regen",
            "setup " + formatSecondsTrimmed(static_cast<double>(toNanos(k_buckler_setup)) * 1e-9) +
                " s",
        };
    }
    if (t == weapon::WeaponType::k_speed_lance) {
        auto const kmh = [](suit::SuitType suit) {
            return std::to_string(
                std::llround(speedLanceOneShotSpeed(suit).numerical_value_in(m / s) * 3.6));
        };
        return {
            std::string(weapon::describe(t).display_name),
            "per hit " + std::to_string(k_speed_lance_base_hitpoints) + " + speed\xC2\xB2 (armor)",
            "knockback " + roundedNewtonSeconds(spec.hit_impulse) + " N\xC2\xB7s",
            "one-shot " + kmh(suit::SuitType::k_light) + " / " + kmh(suit::SuitType::k_medium) +
                " / " + kmh(suit::SuitType::k_heavy) + " km/h",
        };
    }
    std::vector<std::string> lines{
        std::string(weapon::describe(t).display_name),
        "per hit " + std::to_string(meleeHitArmorDamage(t)) + " (armor)",
        "knockback " + roundedNewtonSeconds(spec.hit_impulse) + " N\xC2\xB7s",
    };
    if (!meleeIsShock(t)) return lines;
    lines.push_back("Energy cost " + std::to_string(spec.energy_cost));
    lines.push_back("Hit: " + std::to_string(k_shock_damage_percent_of_energy) +
                    " % of target energy, overcharge " + formatSecondsTrimmed(overchargeSeconds()) +
                    " s");
    return lines;
}

std::string grenadeBlastLine(weapon::ImpactBehavior chassis, weapon::PayloadType payload) {
    weapon::WeaponType const w = weapon::armThrowWeapon(chassis, payload);
    weapon::Explosion const& explosion = *extension<weapon::Explosion>(w);
    char radius[32];
    std::snprintf(radius, sizeof radius, "%.1f", explosion.radius.numerical_value_in(m));
    if (payload == weapon::PayloadType::k_rubber) {
        return std::string("Patch radius ") + radius +
               "\xC2\xA0"
               "m, lasts " +
               formatSecondsTrimmed(static_cast<double>(toNanos(k_rubber_patch_lifetime_ns)) *
                                    1e-9) +
               "\xC2\xA0"
               "s";
    }
    std::string const shock = payload == weapon::PayloadType::k_shock ? " + shock" : "";
    return "Blast " + std::to_string(std::llround(blastCentreHitpoints(w))) +
           "\xC2\xA0"
           "hp" +
           shock + ", knockback " + roundedNewtonSeconds(explosion.peak_impulse) +
           "\xC2\xA0"
           "N\xC2\xB7s, splash " +
           radius +
           "\xC2\xA0"
           "m";
}

}  // namespace game
}  // namespace unbound
