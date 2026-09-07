#pragma once

#include <array>
#include <string>

#include "src/unbound/physics/loadout.hpp"

// What the loadout screen shows per loadout row: suit stats and per-slot weapon names/DPS, read
// straight from the game's own tables (physics/suit.hpp, physics/weapon_table.hpp) -- one source
// of truth, no duplicated numbers (GUIDELINES.md). Pure, renderer-free leaf.
namespace unbound::app {

/// \brief One loadout's read-only stats readout: the suit's own numbers, plus each slot's weapon
///   name and a relative damage-per-second estimate, plus the arm's grenade line.
///   `weapon_names`/`dps_estimate` are indexed by `InventorySlot`, same as `Loadout::weapons`.
struct LoadoutStats {
    std::string suit_name;
    double mass_kg = 0.0;
    int energy_max = 0;
    int armor_max = 0;
    std::array<std::string, k_inventory_slot_count> weapon_names;
    std::array<double, k_inventory_slot_count> dps_estimate{};
    /// The suit's own `grenadeCount()` (physics/suit.hpp) for a plain grenade arm, or
    /// `armCapacity(suit, arm_item)`'s pouch size for the protector/railgun/grapple.
    int grenade_count = 0;
    /// Per `arm_item` (PLAN-arm-alternatives): "<count> x Protector turret" for the protector;
    /// "<count> shots (middle dot) Railgun" for `k_weapon` with the railgun; "Arm: <weapon name>"
    /// for `k_weapon` with any other arm weapon; "<count> x Grapple" for the grapple; otherwise
    /// "<count> x <chassis> <payload>" with the chassis/payload tokens capitalized, e.g.
    /// "3 x Bouncy Explosive".
    std::string grenade_line;
};

/// \brief `loadout`'s stats readout, read from `suit.hpp`, `k_weapon_table` and
///   `physics/grenade.hpp`'s token functions only.
/// \detail `suit_name`/`mass_kg`/`energy_max`/`armor_max` are `loadout.suit`'s own
///   `name()`/`mass()`/`energyMax()`/`armorMax()`. Per slot: an empty (`k_none`) slot gives an
///   empty name and a `dps_estimate` of 0; otherwise the name is `weaponSpec(w).name` and
///   `dps_estimate` is `damage_percent / 100 * pellets * (1e9 / fire_cooldown_ns)` for a row with a
///   non-zero cooldown and at least one pellet (every firing weapon), 0 for a row that never spawns
///   a projectile (melee, `pellets == 0`) -- a relative figure for comparing rows, not a balance
///   promise (this covers `InventorySlot::k_arm`'s own entry too, e.g. the railgun's dps at its
///   1.5s cooldown). `grenade_count` is `armCapacity(loadout.suit, loadout.arm_item)`;
///   `grenade_line` is per `arm_item` as documented on the struct field itself.
[[nodiscard]] LoadoutStats loadoutStats(Loadout const& loadout);

}  // namespace unbound::app
