#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/projectile_kind.hpp"
#include "src/unbound/physics/slot.hpp"

namespace unbound {

/// \brief Every weapon the game can put in an inventory slot, plus the two sentinels
///   (`k_arm_throw`, never in a slot; `k_none`, an empty slot). Declaration order is the wire
///   index (`sync/serialization.cpp`'s range check is `< k_weapon_type_count`) and the row order
///   of `k_weapon_table` below -- `weaponSpec` reads it as a direct index, so the two must never
///   drift apart.
enum class WeaponType : std::uint8_t {
    k_melee,
    k_pistol,
    k_shotgun,
    k_thumper,
    k_chaingun_s,
    k_chaingun_m,
    k_chaingun_l,
    k_disc_launcher_s,
    k_disc_launcher_m,
    k_disc_launcher_l,
    k_grenade_launcher_s,
    k_grenade_launcher_m,
    k_grenade_launcher_l,
    k_mortar,
    k_arm_throw,
    /// An empty inventory slot: never fired, never a table row a weapon-select rule may switch
    /// to. Last in the enum so it rides the wire as the sentinel past every real weapon.
    k_none,
};

/// \brief Number of `WeaponType` values, `k_none` included (a `Loadout` slot rides it on the
///   wire) -- the range check every wire decoder of a `WeaponType` byte rejects at or past.
inline constexpr std::size_t k_weapon_type_count = 16;

/// \brief One catalogue row: everything `firingPropertiesForWeapon`/`weaponName`/
///   `slotCategoryForWeapon`/`projectileKindForWeapon` used to hold per-CRTP-class, now plain
///   data read by index. `damage_percent` scales the projectile's yield (both the direct-hit
///   damage and, for an exploding kind, the splash) relative to the kind's own numbers -- 100 is
///   unscaled. `pellets` is the number of projectiles one fire request spawns (1 for every row but
///   the shotgun's 6) -- `pellets == 0` marks a row that never spawns a projectile at all: `k_none`
///   (an empty slot) and `k_melee` (a swing, resolved by `resolveMeleeHits`/`melee_table.hpp`
///   instead of a projectile).
struct WeaponSpec {
    WeaponType type = WeaponType::k_none;
    std::string_view name;
    SlotCategory slot = SlotCategory::k_melee;
    ProjectileKind kind = ProjectileKind::k_test_ball;
    NanosecondI64 fire_cooldown = 0 * ns;
    double launch_speed_mm_per_second = 0.0;
    bool automatic = false;
    std::uint8_t damage_percent = 100;
    std::uint8_t pellets = 1;
};

/// \brief The weapon catalogue: one `WeaponSpec` row per `WeaponType` enumerator, in that same
///   declaration order, so `weaponSpec` can index straight into this array.
/// \detail Every number below without a direct CSV figure ("csvs/unbound - numbers - weapons.csv"
///   gives qualitative rate-of-fire/damage tags, not literal numbers, beyond the muzzle speeds it
///   does state) is an invented, clearly-flagged seed -- tune by playtest.
inline constexpr std::array<WeaponSpec, k_weapon_type_count> k_weapon_table = {{
    // melee: never spawns a projectile (pellets 0) -- resolveMeleeHits (physics_world.hpp) and
    // melee_table.hpp's k_melee_table own its actual reach/damage/timing. kind/fire_cooldown/
    // launch_speed/automatic are unused leftovers of this row's shape, kept at neutral values.
    {WeaponType::k_melee, "Melee", SlotCategory::k_melee, ProjectileKind::k_test_ball, 0 * ns, 0.0,
     false, 100, 0},
    // pistol: CSV "fast, low" -- semi-auto, moderate rate, below-average damage.
    {WeaponType::k_pistol, "Pistol", SlotCategory::k_sidearm, ProjectileKind::k_chaingun_round,
     150'000'000 * ns, 833'333.33, false, 60, 1},
    // shotgun: CSV "slow, low (high burst), fixed spread pattern" -- 6 pellets/shot, slow reload.
    {WeaponType::k_shotgun, "Shotgun", SlotCategory::k_sidearm, ProjectileKind::k_chaingun_round,
     900'000'000 * ns, 833'333.33, false, 50, 6},
    // thumper: CSV "slow, medium-, medium splash".
    {WeaponType::k_thumper, "Thumper", SlotCategory::k_sidearm, ProjectileKind::k_grenade,
     1'000'000'000 * ns, 69'444.44, false, 70, 1},
    // chaingun s/m/l: CSV "fast/faster/fastest" -- same damage, strictly shorter cooldown per
    // size step.
    {WeaponType::k_chaingun_s, "Chaingun S", SlotCategory::k_small,
     ProjectileKind::k_chaingun_round, 66'666'667 * ns, 833'333.33, true, 100, 1},
    {WeaponType::k_chaingun_m, "Chaingun M", SlotCategory::k_medium,
     ProjectileKind::k_chaingun_round, 50'000'000 * ns, 833'333.33, true, 100, 1},
    {WeaponType::k_chaingun_l, "Chaingun L", SlotCategory::k_large,
     ProjectileKind::k_chaingun_round, 40'000'000 * ns, 833'333.33, true, 100, 1},
    // disc launcher s/m/l: CSV "medium+/high-/high" dps at equal rate of fire -- same cooldown,
    // strictly increasing damage per size step.
    {WeaponType::k_disc_launcher_s, "Disc Launcher S", SlotCategory::k_small,
     ProjectileKind::k_disc, 666'666'667 * ns, 138'888.89, false, 100, 1},
    {WeaponType::k_disc_launcher_m, "Disc Launcher M", SlotCategory::k_medium,
     ProjectileKind::k_disc, 666'666'667 * ns, 138'888.89, false, 125, 1},
    {WeaponType::k_disc_launcher_l, "Disc Launcher L", SlotCategory::k_large,
     ProjectileKind::k_disc, 666'666'667 * ns, 138'888.89, false, 150, 1},
    // grenade launcher s/m/l: CSV "medium-/medium/medium+".
    {WeaponType::k_grenade_launcher_s, "Grenade Launcher S", SlotCategory::k_small,
     ProjectileKind::k_grenade, 666'666'667 * ns, 69'444.44, false, 100, 1},
    {WeaponType::k_grenade_launcher_m, "Grenade Launcher M", SlotCategory::k_medium,
     ProjectileKind::k_grenade, 666'666'667 * ns, 69'444.44, false, 125, 1},
    {WeaponType::k_grenade_launcher_l, "Grenade Launcher L", SlotCategory::k_large,
     ProjectileKind::k_grenade, 666'666'667 * ns, 69'444.44, false, 150, 1},
    // mortar: as today -- heavy/large only.
    {WeaponType::k_mortar, "Mortar", SlotCategory::k_large, ProjectileKind::k_mortar,
     1'500'000'000 * ns, 55'555.56, false, 100, 1},
    // arm_throw: PLAN-arm-weapon's numbers, unchanged -- files under the melee slot category
    // since every suit already satisfies k_melee (the arm needs no slot of its own).
    {WeaponType::k_arm_throw, "Arm", SlotCategory::k_melee, ProjectileKind::k_grenade,
     1'000'000'000 * ns, 41'666.67, false, 100, 1},
    // none: an empty slot -- never fired (validateLoadout never lets it reach step()'s fire path).
    {WeaponType::k_none, "(empty)", SlotCategory::k_melee, ProjectileKind::k_test_ball, 0 * ns, 0.0,
     false, 0, 0},
}};

/// \brief The catalogue row for `t`.
/// \pre `t` is a valid `WeaponType` (`static_cast<std::size_t>(t) < k_weapon_type_count`).
[[nodiscard]] constexpr WeaponSpec const& weaponSpec(WeaponType t) {
    return k_weapon_table[static_cast<std::size_t>(t)];
}

/// \brief `t`'s lowercase snake_case config token (`k_disc_launcher_s` -> "disc_launcher_s",
///   `k_none` -> "none"), derived one-to-one from the `WeaponType` enumerator name. What the
///   `loadouts` config domain's suit/weapon-slot fields store on disk and round-trip through
///   (config/game_config_fields.hpp's `EnumField::choices`, filled by
///   app/loadout_config.hpp's `installLoadoutChoices`) -- as opposed to `weaponSpec(t).name`,
///   which is the capitalized text a screen or a form label shows a player.
/// \pre `t` is a valid `WeaponType` (`static_cast<std::size_t>(t) < k_weapon_type_count`).
[[nodiscard]] constexpr std::string_view weaponConfigToken(WeaponType t) {
    switch (t) {
        case WeaponType::k_melee:
            return "melee";
        case WeaponType::k_pistol:
            return "pistol";
        case WeaponType::k_shotgun:
            return "shotgun";
        case WeaponType::k_thumper:
            return "thumper";
        case WeaponType::k_chaingun_s:
            return "chaingun_s";
        case WeaponType::k_chaingun_m:
            return "chaingun_m";
        case WeaponType::k_chaingun_l:
            return "chaingun_l";
        case WeaponType::k_disc_launcher_s:
            return "disc_launcher_s";
        case WeaponType::k_disc_launcher_m:
            return "disc_launcher_m";
        case WeaponType::k_disc_launcher_l:
            return "disc_launcher_l";
        case WeaponType::k_grenade_launcher_s:
            return "grenade_launcher_s";
        case WeaponType::k_grenade_launcher_m:
            return "grenade_launcher_m";
        case WeaponType::k_grenade_launcher_l:
            return "grenade_launcher_l";
        case WeaponType::k_mortar:
            return "mortar";
        case WeaponType::k_arm_throw:
            return "arm_throw";
        case WeaponType::k_none:
            return "none";
    }
    return "none";
}

/// \brief The inverse of `weaponConfigToken`: the `WeaponType` whose token equals `token`, or
///   `k_none` for any token that names no row (an unrecognized string reads as an empty slot; the
///   literal "none" resolves the same way, since `weaponConfigToken(k_none)` is itself "none" and
///   the row is still in `k_weapon_table`).
/// \detail Linear scan over `k_weapon_table` (16 rows) -- what the `loadouts` config domain's read
///   side (`app/loadout_config.hpp`'s `loadoutFromConfig`) round-trips a saved token through.
[[nodiscard]] constexpr WeaponType weaponFromConfigToken(std::string_view token) {
    for (WeaponSpec const& row : k_weapon_table) {
        if (weaponConfigToken(row.type) == token) return row.type;
    }
    return WeaponType::k_none;
}

/// \brief One shotgun pellet's aim offset, as mixes of the fire direction's right/up basis
///   (see `spawnFiredProjectile`'s `pellet_index`) -- baked as small `tan`-like fractions rather
///   than an angle, so pellet spawning stays trig-free.
struct ShotgunPelletMix {
    double right_mix = 0.0;
    double up_mix = 0.0;
};

/// \brief The shotgun's fixed 6-pellet spread pattern (an engineering choice, ~2 degree cones):
///   one centred pellet plus five offset around it. Indexed by `spawnFiredProjectile`'s
///   `pellet_index`.
/// \detail Every row's `up_mix` is distinct on purpose: in a clamped (2D) session,
///   `physics_world.cpp`'s `projectOntoSlice` collapses a projectile's velocity onto the slice
///   line, which zeroes exactly the `right_mix` axis (perpendicular to the slice) -- only
///   `up_mix` (vertical) survives. Two rows sharing an `up_mix` would land on the literal same
///   post-projection trajectory in that mode; keeping all six unique means the fan stays visibly
///   six-wide in both movement modes.
inline constexpr std::array<ShotgunPelletMix, 6> k_shotgun_pattern = {{
    {0.000, 0.000},
    {0.030, 0.010},
    {-0.030, -0.010},
    {0.010, 0.030},
    {-0.010, -0.025},
    {0.020, 0.020},
}};

}  // namespace unbound
