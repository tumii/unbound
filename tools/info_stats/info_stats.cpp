#include <cmath>        // for llround
#include <cstddef>      // for size_t
#include <cstdint>      // for int32_t
#include <cstdio>       // for printf, putchar
#include <optional>     // for optional
#include <string_view>  // for string_view

#include "unbound/common/extension.hpp"                 // for extension
#include "unbound/common/suit/suits.hpp"                // for k_suits, SuitDescription
#include "unbound/common/units.hpp"                     // for kg, m, mm, ns, s
#include "unbound/common/weapon/explosion.hpp"          // for Explosion
#include "unbound/common/weapon/impact_behaviors.hpp"   // for name(ImpactBehavior)
#include "unbound/common/weapon/payloads.hpp"           // for name(PayloadType)
#include "unbound/common/weapon/projectiles.hpp"        // for name(ProjectileType)
#include "unbound/common/weapon/weapon_categories.hpp"  // for name(WeaponCategoryType)
#include "unbound/common/weapon/weapon_table.hpp"       // for magazineRounds, weaponSpinup
#include "unbound/common/weapon/weapons.hpp"            // for k_weapons, WeaponDescription
#include "unbound/game/damage.hpp"                      // for blastCentreHitpoints
#include "unbound/game/shield.hpp"                      // for k_shield_max_hitpoints
#include "unbound/kinematics/jet_ground_effect.hpp"     // for k_jet_ground_effect_range_mm
#include "unbound/kinematics/suit.hpp"                  // for thrustAccel, dashImpulse
#include "unbound/kinematics/tuning.hpp"                // for k_gravity, k_ski_layer
#include "unbound/kinematics/weapon_ttk.hpp"            // for directHit, timeToKill

namespace unbound {
namespace {

/// \brief Writes `text` as a JSON string literal, quotes and backslashes escaped.
void printString(std::string_view text) {
    std::putchar('"');
    for (char const c : text) {
        if (c == '"' || c == '\\') std::putchar('\\');
        std::putchar(c);
    }
    std::putchar('"');
}

/// \brief Writes `"key": ` for the next member of a JSON object.
void printKey(std::string_view key) {
    printString(key);
    std::printf(": ");
}

/// \brief Seconds in `duration`, as a double.
[[nodiscard]] double seconds(NanosecondI64 duration) {
    return static_cast<double>(duration.numerical_value_in(ns)) / 1e9;
}

/// \brief Writes the shared tuning every suit has in common as the `"global"` object.
void printGlobals() {
    printKey("global");
    std::printf("{");
    printKey("shield");
    std::printf("%d, ", static_cast<int>(k_shield_max_hitpoints));
    printKey("shield_regen_delay_s");
    std::printf("%g, ", seconds(k_shield_regen_delay));
    printKey("jet_energy_per_s");
    std::printf("%d, ", static_cast<int>(k_energy_drain_per_second));
    printKey("gravity_m_s2");
    std::printf("%g, ", k_gravity.numerical_value_in(m / (s * s)));
    printKey("run_top_speed_kmh");
    std::printf("%g, ", k_run_top_speed.numerical_value_in(m / s) * 3.6);
    printKey("ski_min_speed_kmh");
    std::printf("%g, ", k_ski_min_speed.numerical_value_in(m / s) * 3.6);
    printKey("ski_layer_m");
    std::printf("%g, ", k_ski_layer.numerical_value_in(m));
    printKey("jet_ground_effect_range_m");
    std::printf("%g", k_jet_ground_effect_range_mm / 1000.0);
    std::printf("}");
}

/// \brief Writes one row of `suit::k_suits` with the kinematics derived from it as a JSON object.
/// \detail `thrust_m_s2` is the jet acceleration (`thrustAccel`), `thrust_to_weight` that over
///   gravity, `dash_kmh` the level dash's velocity change (`dashImpulse(t, 0)`),
///   `dash_overcharge_s` how long a dash suspends regeneration, `air_drag_relative` the drag
///   coefficient over the lightest suit's.
void printSuit(suit::SuitDescription const& row) {
    double const thrust = thrustAccel(row.type).numerical_value_in(m / (s * s));
    std::printf("{");
    printKey("name");
    printString(row.name);
    std::printf(", ");
    printKey("display_name");
    printString(row.display_name);
    std::printf(", ");
    printKey("mass_kg");
    std::printf("%g, ", row.mass.numerical_value_in(kg));
    printKey("height_m");
    std::printf("%g, ", row.height.numerical_value_in(mm) / 1000.0);
    printKey("radius_m");
    std::printf("%g, ", row.radius.numerical_value_in(mm) / 1000.0);
    printKey("armor");
    std::printf("%d, ", static_cast<int>(row.armor));
    printKey("energy");
    std::printf("%d, ", static_cast<int>(row.energy));
    printKey("energy_regen_per_s");
    std::printf("%d, ", static_cast<int>(row.energy_regen_per_second));
    printKey("dash_energy");
    std::printf("%d, ", static_cast<int>(row.dash_energy_cost));
    printKey("dash_kmh");
    std::printf("%g, ", dashImpulse(row.type, 0.0).numerical_value_in(m / s) * 3.6);
    printKey("dash_overcharge_s");
    std::printf("%g, ", seconds(dashOverchargeNs(row.type)));
    printKey("thrusters");
    std::printf("%d, ", static_cast<int>(row.thruster_count));
    printKey("thrust_m_s2");
    std::printf("%g, ", thrust);
    printKey("thrust_to_weight");
    std::printf("%g, ", thrust / k_gravity.numerical_value_in(m / (s * s)));
    printKey("air_drag_relative");
    std::printf("%g, ",
                (row.air_drag / suit::k_suits.front().air_drag).numerical_value_in(mp_units::one));
    printKey("slots");
    std::printf("{");
    printKey("sidearm");
    std::printf("%d, ", static_cast<int>(row.capacity.sidearm));
    printKey("small");
    std::printf("%d, ", static_cast<int>(row.capacity.small));
    printKey("medium");
    std::printf("%d, ", static_cast<int>(row.capacity.medium));
    printKey("large");
    std::printf("%d}, ", static_cast<int>(row.capacity.large));
    printKey("grenades");
    std::printf("%d, ", static_cast<int>(row.grenades));
    printKey("slot_switch_s");
    std::printf("%g}", seconds(row.slot_switch_duration));
}

/// \brief Whether `t` is one of the two melee rows (`k_melee`, `k_shock_lance`).
[[nodiscard]] bool isMeleeRow(weapon::WeaponType t) {
    return t == weapon::WeaponType::k_melee || t == weapon::WeaponType::k_shock_lance;
}

/// \brief Writes one row of `weapon::k_weapons` with its magazine, spin-up, blast and direct-hit
///   damage (weapon_ttk.hpp) as a JSON object.
/// \detail `lifetime_s` is -1 for what stays until removed; `magazine`, `reload_s`, `spinup_s`,
///   `blast_radius_m`, `blast_hp` and `blast_push` are 0 for a weapon without that extension.
///   `blast_hp` is `llround(blastCentreHitpoints(type))`, `blast_push` the Explosion's
///   `peak_impulse` in kg·m/s. `impact_hp` is `directHit(type)->impact_hp`, for the two melee rows
///   `meleeHitArmorDamage(type)`, else 0; `blast_delay_s` is `directHit(type)->blast_delay` in s,
///   else 0; `shot_hp` is `shotHitpoints(type)`, for the two melee rows
///   `meleeHitArmorDamage(type)`; `dps` is `sustainedDps(type)`. `to_kill` and `ttk_s` are arrays
///   in `suit::k_suits` order: `hitsToKill(type, suit)` and `timeToKill(type, suit)` in s, -1 when
///   that is empty.
void printWeapon(weapon::WeaponDescription const& row) {
    weapon::Explosion const* const blast = extension<weapon::Explosion>(row.type);
    std::optional<DirectHit> const hit = directHit(row.type);
    bool const melee = isMeleeRow(row.type);
    std::printf("{");
    printKey("name");
    printString(row.name);
    std::printf(", ");
    printKey("display_name");
    printString(row.display_name);
    std::printf(", ");
    printKey("family");
    printString(row.family);
    std::printf(", ");
    printKey("category");
    printString(weapon::name(row.category));
    std::printf(", ");
    printKey("projectile");
    printString(weapon::name(row.projectile));
    std::printf(", ");
    printKey("projectile_display");
    printString(weapon::displayName(row.projectile));
    std::printf(", ");
    printKey("behavior");
    printString(weapon::name(row.behavior));
    std::printf(", ");
    printKey("behavior_display");
    printString(weapon::displayName(row.behavior));
    std::printf(", ");
    printKey("payload");
    printString(weapon::name(row.payload));
    std::printf(", ");
    printKey("payload_display");
    printString(weapon::displayName(row.payload));
    std::printf(", ");
    printKey("automatic");
    std::printf("%s, ", row.firing.automatic ? "true" : "false");
    printKey("pellets");
    std::printf("%d, ", static_cast<int>(row.firing.pellets));
    printKey("cooldown_s");
    std::printf("%g, ", seconds(row.cooldown));
    printKey("speed_kmh");
    std::printf("%g, ", row.launch_speed.numerical_value_in(mm / s) * 0.0036);
    printKey("lifetime_s");
    std::printf("%g, ", row.lifetime == weapon::k_infinite_lifetime ? -1.0 : seconds(row.lifetime));
    printKey("hit_impulse");
    std::printf("%g, ", row.firing.hit_impulse.numerical_value_in(kg * m / s));
    printKey("magazine");
    std::printf("%d, ", static_cast<int>(magazineRounds(row.type)));
    printKey("reload_s");
    std::printf("%g, ", seconds(magazineReload(row.type)));
    printKey("spinup_s");
    std::printf("%g, ", seconds(weaponSpinup(row.type)));
    printKey("blast_radius_m");
    std::printf("%g, ", blast != nullptr ? blast->radius.numerical_value_in(mm) / 1000.0 : 0.0);
    printKey("blast_hp");
    std::printf("%d, ", static_cast<int>(std::llround(blastCentreHitpoints(row.type))));
    printKey("blast_push");
    std::printf("%g, ",
                blast != nullptr ? blast->peak_impulse.numerical_value_in(kg * m / s) : 0.0);
    printKey("impact_hp");
    std::int32_t impact = 0;
    if (melee) {
        impact = meleeHitArmorDamage(row.type);
    } else if (hit) {
        impact = hit->impact_hp;
    }
    std::printf("%d, ", static_cast<int>(impact));
    printKey("blast_delay_s");
    std::printf("%g, ", hit ? seconds(hit->blast_delay) : 0.0);
    printKey("shot_hp");
    std::printf("%d, ",
                static_cast<int>(melee ? meleeHitArmorDamage(row.type) : shotHitpoints(row.type)));
    printKey("dps");
    std::printf("%g, ", sustainedDps(row.type));
    printKey("to_kill");
    std::printf("[");
    for (std::size_t i = 0; i < suit::k_suits.size(); ++i) {
        std::printf(i > 0 ? ", %d" : "%d",
                    static_cast<int>(hitsToKill(row.type, suit::k_suits[i].type)));
    }
    std::printf("], ");
    printKey("ttk_s");
    std::printf("[");
    for (std::size_t i = 0; i < suit::k_suits.size(); ++i) {
        std::optional<NanosecondI64> const ttk = timeToKill(row.type, suit::k_suits[i].type);
        std::printf(i > 0 ? ", %g" : "%g", ttk ? seconds(*ttk) : -1.0);
    }
    std::printf("]}");
}

}  // namespace
}  // namespace unbound

/// \brief Prints the suit and weapon tables the info page shows, as one JSON object on stdout:
///   `{"global": {...}, "suits": [...], "weapons": [...]}`, suits in `k_suits` order, weapons in
///   `k_weapons` order without the empty slot.
int main() {
    using namespace unbound;
    std::printf("{");
    printGlobals();
    std::printf(",\n");
    printKey("suits");
    std::printf("[\n");
    for (std::size_t i = 0; i < suit::k_suits.size(); ++i) {
        printSuit(suit::k_suits[i]);
        std::printf(i + 1 < suit::k_suits.size() ? ",\n" : "\n");
    }
    std::printf("],\n");
    printKey("weapons");
    std::printf("[\n");
    bool first = true;
    for (weapon::WeaponDescription const& row : weapon::k_weapons) {
        if (row.type == weapon::WeaponType::k_none) continue;
        std::printf(first ? "" : ",\n");
        printWeapon(row);
        first = false;
    }
    std::printf("\n]}\n");
    return 0;
}
