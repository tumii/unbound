#pragma once

#include <array>
#include <cstdint>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/weapon_table.hpp"

namespace unbound {

/// \brief One melee weapon's numbers: the arc `resolveMeleeHits` tests a target against, the
///   damage it removes directly from ARMOR (melee ignores shield), the knockback imparted on a
///   hit, and the swing/cooldown timing `step()` drives `PlayerState::melee_swing_remaining_ns`/
///   `melee_cooldown_remaining` from. Data leaf, one row per melee weapon: today's single default
///   blade, and later variants (shock lance, speed lance, buckler) as new rows, each read by a new
///   branch in `resolveMeleeHits` rather than a change to this shape.
struct MeleeSpec {
    WeaponType type = WeaponType::k_melee;
    MilliMeterF64 range_mm = 0.0 * mm;
    double half_angle_cos = 1.0;
    std::int32_t armor_damage = 0;
    Speed knockback = 0.0 * mm / s;
    NanosecondI64 swing = 0 * ns;
    NanosecondI64 cooldown = 0 * ns;
};

/// Loose seed, hand-tuned by playtest: "csvs/unbound - numbers - weapons.csv" gives melee only the
/// qualitative tag "seldom and should be rewarding" (shield ignored), no literal figures --
/// `range_mm`/`half_angle_cos`/`knockback`/`swing`/`cooldown` below are invented starting points;
/// `armor_damage` is sized against a Light suit's 500 armor (three hits to kill).
inline constexpr std::array<MeleeSpec, 1> k_melee_table = {{
    {WeaponType::k_melee, 2500.0 * mm, 0.5, 200, 3000.0 * mm / s, 250'000'000 * ns,
     700'000'000 * ns},
}};

/// \brief The catalogue row describing the melee weapon `t`.
/// \pre `t`'s own catalogue slot category is `SlotCategory::k_melee` (`weapon.hpp`'s
///   `slotCategoryForWeapon`, not called here so this stays a leaf header) -- `t` names a weapon
///   actually mounted in the melee slot.
/// \detail Every melee weapon shares `k_melee_table`'s single row today; a future weapon adds a
///   row and this indexes into it by `t`.
[[nodiscard]] constexpr MeleeSpec const& meleeSpec(WeaponType t) {
    (void)t;
    return k_melee_table[0];
}

}  // namespace unbound
