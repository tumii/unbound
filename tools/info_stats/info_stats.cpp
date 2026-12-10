/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>    // for max
#include <cmath>        // for llround
#include <cstddef>      // for size_t
#include <cstdint>      // for int32_t
#include <cstdio>       // for printf, putchar
#include <optional>     // for optional
#include <string>       // for string
#include <string_view>  // for string_view

#include "unbound/common/color.hpp"                     // for Color
#include "unbound/common/extension.hpp"                 // for extension
#include "unbound/common/game_version.hpp"              // for formatGameVersion, k_game_version
#include "unbound/common/suit/suits.hpp"                // for k_suits, SuitDescription
#include "unbound/common/units.hpp"                     // for kg, m, mm, ns, s
#include "unbound/common/weapon/explosion.hpp"          // for Explosion
#include "unbound/common/weapon/fuse.hpp"               // for Fuse
#include "unbound/common/weapon/impact_behaviors.hpp"   // for name(ImpactBehavior)
#include "unbound/common/weapon/payloads.hpp"           // for name(PayloadType)
#include "unbound/common/weapon/projectiles.hpp"        // for name(ProjectileType)
#include "unbound/common/weapon/weapon_categories.hpp"  // for name(WeaponCategoryType)
#include "unbound/common/weapon/weapon_table.hpp"       // for magazineRounds, weaponSpinup
#include "unbound/common/weapon/weapons.hpp"            // for k_weapons, WeaponDescription
#include "unbound/game/arm.hpp"                         // for armCapacity, armReloadNs
#include "unbound/game/arm_item.hpp"                    // for ArmItem
#include "unbound/game/damage.hpp"                      // for blastCentreHitpoints
#include "unbound/game/direct_hit.hpp"                  // for nominalDirectHitImpulse
#include "unbound/game/shield.hpp"                      // for k_shield_max_hitpoints
#include "unbound/game/weapon_ttk.hpp"                  // for directHit, timeToKill
#include "unbound/kinematics/explosion.hpp"             // for k_explosion_full_falloff_fraction
#include "unbound/kinematics/jet_ground_effect.hpp"     // for k_jet_ground_effect_range_mm
#include "unbound/kinematics/suit.hpp"                  // for thrustAccel, dashImpulse
#include "unbound/kinematics/tuning.hpp"                // for k_gravity, k_ski_layer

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
/// \detail `tick_s` is the sim tick (`k_physics_tick_ns`) in s, `full_falloff_fraction` is
///   `k_explosion_full_falloff_fraction`, `game_version` is `formatGameVersion(k_game_version)`.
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
    std::printf("%g, ", k_jet_ground_effect_range_mm / 1000.0);
    printKey("tick_s");
    std::printf("%.17g, ", static_cast<double>(k_physics_tick_ns) / 1e9);
    printKey("full_falloff_fraction");
    std::printf("%.17g, ", k_explosion_full_falloff_fraction);
    printKey("game_version");
    printString(formatGameVersion(k_game_version));
    std::printf("}");
}

/// \brief Writes one row of `suit::k_suits` with the kinematics derived from it as a JSON object.
/// \detail `armor_damage_reduction` directly follows `armor`. `thrust_m_s2` is the jet acceleration
/// (`thrustAccel`), `thrust_to_weight` that over
///   gravity, `dash_kmh` the level dash's velocity change (`dashImpulse(t, 0)`),
///   `dash_overcharge_s` how long a dash suspends regeneration, `air_drag_relative` the suit's
///   relative air drag force (`SuitDescription::relative_air_drag`), `kill_hp` the hitpoints it
///   loses before dying (`killHitpoints`).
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
    printKey("armor_damage_reduction");
    std::printf("%d, ", static_cast<int>(row.armor_damage_reduction));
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
    std::printf("%g, ", static_cast<double>(row.relative_air_drag));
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
    std::printf("%g, ", seconds(row.slot_switch_duration));
    printKey("kill_hp");
    std::printf("%lld}", static_cast<long long>(killHitpoints(row.type)));
}

/// \brief Whether `t` is a melee-category row.
[[nodiscard]] bool isMeleeRow(weapon::WeaponType t) {
    return weapon::describe(t).category == weapon::WeaponCategoryType::k_melee;
}

/// \brief Writes one row of `weapon::k_weapons` with its magazine, spin-up, blast and direct-hit
///   damage (weapon_ttk.hpp) as a JSON object.
/// \detail `lifetime_s` is -1 for what stays until removed; `magazine`, `reload_s`, `spinup_s`,
///   `blast_radius_m`, `blast_hp` and `blast_push` are 0 for a weapon without that extension.
///   `blast_hp` is `llround(blastCentreHitpoints(type))`, `blast_push` the Explosion's
///   `peak_impulse` in kg·m/s. `hit_impulse` is the push of the nominal contact (a direct hit, or
///   the bounce of a row that always bounces) on the nominal target,
///   `nominalDirectHitImpulse(type)`, in kg·m/s. `impact_hp` is `directHit(type)->impact_hp`, for a
///   melee-category row `meleeHitArmorDamage(type)`, else 0; `blast_delay_s` is
///   `directHit(type)->blast_delay` in s, else 0; `shot_hp` is `shotHitpoints(type)`, for a
///   melee-category row `meleeHitArmorDamage(type)`; `dps` is `shownDps(sustainedDps(type))`;
///   `splash_dps` is `shownDps(sustainedSplashDps(type))`, both whole numbers. `to_kill` and
///   `ttk_s` are arrays in `suit::k_suits` order: `hitsToKill(type, suit)` and `timeToKill(type,
///   suit)` in s, -1 when that is empty. `color` is `weapon::color(type)` as `"#rrggbb"` (alpha
///   dropped). `graphed` is `isSlotDamageRow(type)`; `shot_ticks` is `[shotTick(type, 0), ...,
///   shotTick(type, N)]` with `N = max(1, magazineRounds(type))` for a graphed row, `[]` otherwise,
///   so shot k leaves on `shot_ticks[k % N] + (k / N) * (shot_ticks[N] - shot_ticks[0])`.
///   `blast_delay_ticks` is `ticksCovering(directHit(type)->blast_delay)` and `impact_delay_ticks`
///   is `ticksCovering(directHit(type)->impact_delay)`, each 0 without a direct hit. `arm_delay_s`,
///   `fuse_after_impact_s`, `bounce_window_s` and `hard_fuse_s` are the `weapon::Fuse` fields in
///   s, 0 without a Fuse. `pouch_shots` is `armCapacity(suit, ArmItem::k_weapon)` in
///   `suit::k_suits` order for the railgun, `[]` otherwise; `pouch_refill_s` is
///   `armReloadNs(ArmItem::k_weapon)` in s for the railgun, else 0.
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
    std::printf("%g, ", nominalDirectHitImpulse(row.type).numerical_value_in(kg * m / s));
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
    std::printf("%lld, ", static_cast<long long>(shownDps(sustainedDps(row.type))));
    printKey("splash_dps");
    std::printf("%lld, ", static_cast<long long>(shownDps(sustainedSplashDps(row.type))));
    Color const tint = weapon::color(row.type);
    printKey("color");
    std::printf("\"#%02x%02x%02x\", ", static_cast<unsigned>(tint.r), static_cast<unsigned>(tint.g),
                static_cast<unsigned>(tint.b));
    bool const graphed = isSlotDamageRow(row.type);
    printKey("graphed");
    std::printf("%s, ", graphed ? "true" : "false");
    printKey("shot_ticks");
    std::printf("[");
    if (graphed) {
        std::size_t const rounds = std::max<std::size_t>(1, magazineRounds(row.type));
        for (std::size_t k = 0; k <= rounds; ++k) {
            std::printf(k > 0 ? ", %lld" : "%lld", static_cast<long long>(*shotTick(row.type, k)));
        }
    }
    std::printf("], ");
    printKey("blast_delay_ticks");
    std::printf("%lld, ", static_cast<long long>(hit ? ticksCovering(hit->blast_delay) : 0));
    printKey("impact_delay_ticks");
    std::printf("%lld, ", static_cast<long long>(hit ? ticksCovering(hit->impact_delay) : 0));
    weapon::Fuse const* const fuse = extension<weapon::Fuse>(row.type);
    printKey("arm_delay_s");
    std::printf("%g, ", fuse != nullptr ? seconds(fuse->arm_delay) : 0.0);
    printKey("fuse_after_impact_s");
    std::printf("%g, ", fuse != nullptr ? seconds(fuse->fuse_after_impact) : 0.0);
    printKey("bounce_window_s");
    std::printf("%g, ", fuse != nullptr ? seconds(fuse->bounce_window) : 0.0);
    printKey("hard_fuse_s");
    std::printf("%g, ", fuse != nullptr ? seconds(fuse->hard_fuse) : 0.0);
    bool const pouch = row.type == weapon::WeaponType::k_railgun;
    printKey("pouch_shots");
    std::printf("[");
    for (std::size_t i = 0; pouch && i < suit::k_suits.size(); ++i) {
        std::printf(i > 0 ? ", %d" : "%d",
                    static_cast<int>(armCapacity(suit::k_suits[i].type, ArmItem::k_weapon)));
    }
    std::printf("], ");
    printKey("pouch_refill_s");
    std::printf("%g, ", pouch ? seconds(armReloadNs(ArmItem::k_weapon)) : 0.0);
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
