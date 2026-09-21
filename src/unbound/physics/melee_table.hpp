#pragma once

#include <array>
#include <cstdint>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/shock.hpp"
#include "src/unbound/physics/weapon_table.hpp"

namespace unbound {

/// \brief One melee weapon's numbers: the arc `resolveMeleeHits` tests a target against, the
///   damage it removes directly from ARMOR (melee ignores shield), the knockback imparted on a
///   hit, and the swing/cooldown timing `step()` drives `PlayerState::melee_swing_remaining_ns`/
///   `melee_cooldown_remaining` from. Data leaf, one row per melee weapon: the default blade, the
///   shock lance (PLAN-night8-shock-lance), and later variants (speed lance, buckler) as new rows,
///   each read by a new branch in `resolveMeleeHits` rather than a change to this shape.
struct MeleeSpec {
    WeaponType type = WeaponType::k_melee;
    MilliMeterF64 range_mm = 0.0 * mm;
    double half_angle_cos = 1.0;
    std::int32_t armor_damage = 0;
    Speed knockback = 0.0 * mm / s;
    NanosecondI64 swing = 0 * ns;
    NanosecondI64 cooldown = 0 * ns;
    /// PLAN-night8-shock-lance: whether a hit replaces `armor_damage` with
    /// `shockHitpoints(target.energy, 1.0)` (physics/shock.hpp) and raises the target's own
    /// `overcharge_remaining_ns` to at least `k_overcharge_ns`, even when that damage is 0 -- see
    /// `resolveMeleeHits`' own shock branch. `false` (the default blade's own behaviour) for every
    /// row that just removes `armor_damage`.
    bool shock = false;
    /// PLAN-night8-shock-lance: energy the wielder pays when a swing commits -- a press with less
    /// energy currently banked than this is ignored outright (no swing, no cooldown), same as an
    /// arm press during cooldown; the cost is paid once per committed swing, whether or not it
    /// hits. `0` (the default) means free, the blade's own behaviour.
    std::int32_t energy_cost = 0;
};

/// Loose seed, hand-tuned by playtest: "csvs/unbound - numbers - weapons.csv" gives melee only the
/// qualitative tag "seldom and should be rewarding" (shield ignored), no literal figures --
/// `range_mm`/`half_angle_cos`/`knockback`/`swing`/`cooldown` below are invented starting points;
/// `armor_damage` is sized against a Light suit's 500 armor (three hits to kill). The shock lance
/// row (PLAN-night8-shock-lance) shares the blade's own range/arc/swing/cooldown ("same feel"),
/// deals no direct armor_damage (its damage is `shockHitpoints`, computed at hit time from the
/// TARGET's own energy, not a table figure), knocks back at `k_shock_impulse_percent` (shock.hpp)
/// of the blade's own knockback ("a shock hit pushes half as hard" -- the CSV's shock-grenade
/// reasoning reused), and costs `energy_cost` 250 (engineering seed: a quarter of a light suit's
/// 1000 energy -- the same figure a full-energy light loses to a shock hit -- flagged for
/// playtest).
inline constexpr std::array<MeleeSpec, 2> k_melee_table = {{
    {WeaponType::k_melee, 2500.0 * mm, 0.5, 200, 3000.0 * mm / s, 250'000'000 * ns,
     700'000'000 * ns, false, 0},
    {WeaponType::k_shock_lance, 2500.0 * mm, 0.5, 0,
     3000.0 * mm / s * k_shock_impulse_percent / 100, 250'000'000 * ns, 700'000'000 * ns, true,
     250},
}};

/// \brief The catalogue row describing the melee weapon `t`: the shock-lance row for
///   `k_shock_lance`, the blade row for every other value.
/// \pre `t`'s own catalogue slot category is `SlotCategory::k_melee` (`weapon.hpp`'s
///   `slotCategoryForWeapon`, not called here so this stays a leaf header) -- `t` names a weapon
///   actually mounted in the melee slot.
/// \detail `k_melee_table` has exactly two rows today (PLAN-night8-shock-lance); a future melee
///   weapon adds a row and a new branch here.
[[nodiscard]] constexpr MeleeSpec const& meleeSpec(WeaponType t) {
    if (t == WeaponType::k_shock_lance) return k_melee_table[1];
    return k_melee_table[0];
}

}  // namespace unbound
