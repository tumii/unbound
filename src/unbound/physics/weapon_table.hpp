#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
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
    k_ball_launcher,
    k_chaingun_s,
    k_chaingun_m,
    k_chaingun_l,
    k_disc_launcher_s,
    k_disc_launcher_m,
    k_disc_launcher_l,
    /// PLAN-shuriken-launcher: a direct-hit-only disc -- no splash, all of its damage on the hit.
    k_shuriken_launcher_s,
    k_shuriken_launcher_m,
    k_shuriken_launcher_l,
    /// PLAN-impaler: a magazine-fed crossbow -- fires its whole magazine as a fast burst, then
    /// reloads for a long time. Direct-hit family (no splash); see `k_impaler_ex_s` for the
    /// explosive-tip family.
    k_impaler_s,
    k_impaler_m,
    k_impaler_l,
    /// PLAN-impaler: the impaler's explosive-tip family -- same magazine/burst rule, a small splash
    /// on top of a smaller direct-hit damage.
    k_impaler_ex_s,
    k_impaler_ex_m,
    k_impaler_ex_l,
    k_grenade_launcher_s,
    k_grenade_launcher_m,
    k_grenade_launcher_l,
    k_mortar,
    /// PLAN-arm-alternatives: the arm-slot-exclusive railgun (`arm_only` below) -- a near-hitscan
    /// slug fired from `InventorySlot::k_arm`, never from any other slot.
    k_railgun,
    /// PLAN-night8-shock-lance: the melee slot's second weapon -- trades the blade's raw armor
    /// damage for an energy-proportional hit that also overcharges the target
    /// (`physics/melee_table.hpp`'s `MeleeSpec::shock`/`energy_cost`, `resolveMeleeHits`'s shock
    /// branch). Inserted directly before `k_arm_throw` (least shifting of existing enumerator
    /// values).
    k_shock_lance,
    k_arm_throw,
    /// An empty inventory slot: never fired, never a table row a weapon-select rule may switch
    /// to. Last in the enum so it rides the wire as the sentinel past every real weapon.
    k_none,
};

/// \brief Number of `WeaponType` values, `k_none` included (a `Loadout` slot rides it on the
///   wire) -- the range check every wire decoder of a `WeaponType` byte rejects at or past.
inline constexpr std::size_t k_weapon_type_count = 28;

/// \brief How a weapon delivers its damage, for the physics/weapon_rating.hpp rating rule:
///   `k_explosive` (splash-driven, the disc/grenade family), `k_direct_impact` (no splash, all
///   damage on the hit), `k_sustained` (many small hits, chaingun-like), `k_alpha` (a big single
///   burst with a long gap, shotgun/mortar).
enum class DamageProfile : std::uint8_t { k_explosive, k_direct_impact, k_sustained, k_alpha };

/// \brief One catalogue row: everything `firingPropertiesForWeapon`/`weaponName`/
///   `slotCategoryForWeapon`/`projectileKindForWeapon` used to hold per-CRTP-class, now plain
///   data read by index. `damage_percent` scales the projectile's yield (both the direct-hit
///   damage and, for an exploding kind, the splash) relative to the kind's own numbers -- 100 is
///   unscaled. `pellets` is the number of projectiles one fire request spawns (1 for every row but
///   the shotgun's 6) -- `pellets == 0` marks a row that never spawns a projectile at all: `k_none`
///   (an empty slot) and `k_melee` (a swing, resolved by `resolveMeleeHits`/`melee_table.hpp`
///   instead of a projectile). `flat_hit_damage` is hitpoints added to a direct hit's
///   kinetic-energy damage BEFORE `damage_percent` scales the sum (see
///   `resolveProjectileCollisions`) -- 0 for every exploding kind (their yield is splash-driven);
///   nonzero for the bullet-firing rows (pistol/shotgun/chaingun), which otherwise deal only a
///   few hitpoints per hit at their muzzle speeds. `arm_only` (PLAN-arm-alternatives) marks a row
///   that fits ONLY `InventorySlot::k_arm` and nothing else (the railgun) -- `false` for every
///   other row, including every weapon that also happens to fit the arm slot by its own
///   `slot`/category (a sidearm/small weapon carried there). `profile` (PLAN-weapons-rating-
///   baseline) is the row's `DamageProfile` classification, read by `physics/weapon_rating.hpp`'s
///   `targetDps`/`ratingApplies` -- the simulation kernel itself never reads it. Left at the
///   default `k_explosive` as inert filler on every row `ratingApplies` excludes but the railgun
///   (never rated, but classified `k_direct_impact` for when a later plan needs its own target).
///   `magazine` (PLAN-impaler) is the number of rounds a fresh magazine holds, 0 for every row
///   without one (every weapon before the impaler family) -- see `physics/physics_world.hpp`'s
///   `stepMagazine` for the magazine rule `step()` applies per tick to a row with `magazine > 0`.
///   `magazine_reload` is the time a fully-spent magazine takes to refill; meaningless (and 0)
///   while `magazine == 0`.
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
    double flat_hit_damage = 0.0;
    bool arm_only = false;
    DamageProfile profile = DamageProfile::k_explosive;
    std::uint8_t magazine = 0;
    NanosecondI64 magazine_reload = 0 * ns;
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
    // pistol: CSV "fast, low" -- semi-auto, moderate rate, below-average damage. flat_hit_damage
    // 90, damage_percent 60 unchanged by PLAN-night4-weapon-pips-pistol-magazine (developer
    // 2026-09-20: "keep per shot damage... but the dps might not be fully nerved if the max fire
    // rate is increased"). No longer rated (weapon_rating.hpp's ratingApplies now excludes it,
    // like the railgun/mortar): a 12-round magazine with a 1s reload replaces the former
    // unlimited-ammo semi-auto, and the cooldown drops 150ms -> 100ms (an engineering choice --
    // 10 shots/s tops out above sustained human clicking, so a fire-repeat script gains nothing).
    // PLAN-chaingun-mass-mortar-unique: k_chaingun_round dropped from 0.25kg to 0.15kg, losing
    // k_damage_per_joule * 0.5 * 0.10kg * (833.33 m/s)^2 ~= 2.00 hp of kinetic damage per hit at
    // muzzle speed -- flat_hit_damage raised by that same 2.00 (88 -> 90) so nominalShotDamage is
    // unchanged. Arithmetic (for the record, not a test value): one shot ~= (~3 kinetic + 90) *
    // 0.6 ~= 56 hp; a full 12-round magazine cycle = 11 * 0.1s + 1s reload = 2.1s -> ~= 319 hp/s
    // against the former (rated) 371 hp/s target (~86%); the in-magazine burst alone runs
    // ~= 558 hp/s, capped by the 100ms cooldown itself.
    {WeaponType::k_pistol, "Pistol", SlotCategory::k_sidearm, ProjectileKind::k_chaingun_round,
     100'000'000 * ns, 833'333.33, false, 60, 1, 90.0, false, DamageProfile::k_sustained, 12,
     1'000'000'000 * ns},
    // shotgun: CSV "slow, low (high burst), fixed spread pattern" -- 6 pellets/shot, slow reload.
    // Rated sidearm/alpha (PLAN-weapons-rating-baseline): target 281 hp/s = 750 * 75% * 50%.
    // flat_hit_damage 79 (per pellet), damage_percent 50, 6 pellets, 900ms cooldown ->
    // 6 * (~5 + 79) * 0.5 / 0.9 ~= 280 hp/s. PLAN-chaingun-mass-mortar-unique: same +2.00
    // flat_hit_damage compensation as the pistol/chainguns (79 -> 81), same k_chaingun_round mass
    // drop, same muzzle speed.
    {WeaponType::k_shotgun, "Shotgun", SlotCategory::k_sidearm, ProjectileKind::k_chaingun_round,
     900'000'000 * ns, 833'333.33, false, 50, 6, 81.0, false, DamageProfile::k_alpha},
    // thumper: an impact kinetic grenade with a sidearm-class reload. Rated sidearm/explosive
    // (PLAN-weapons-rating-baseline): target 562.5 hp/s = 750 * 75% * 100%. PLAN-night1-launcher-
    // kinetic: became a kinetic round (grenadeSpecForFiredWeapon, projectile.cpp) -- half damage,
    // double rate of fire, DPS kept: damage_percent 150 -> 75 (halved), 800ms -> 400ms cooldown
    // (halved) -> 300 * 0.75 / 0.4 = 562.5 hp/s, unchanged. Push is capped (see
    // physics/grenade.hpp's kineticImpulsePercent), no forced flag drop (FlagDropKind,
    // events.hpp). Chassis (impact) is decided at spawn (projectile.cpp), not part of this table.
    {WeaponType::k_thumper, "Thumper", SlotCategory::k_sidearm, ProjectileKind::k_grenade,
     400'000'000 * ns, 69'444.44, false, 75, 1, 0.0, false, DamageProfile::k_explosive},
    // ball launcher: PLAN-tutorial-map's teaching sidearm -- a slow (30 m/s), visible, bouncy
    // k_test_ball round with a 1s cooldown so a shot's flight and impact stay easy to follow.
    // flat_hit_damage 20: a ball takes a visible bite out of a 500 shield without out-racing the
    // regen gate on its own.
    {WeaponType::k_ball_launcher, "Ball Launcher", SlotCategory::k_sidearm,
     ProjectileKind::k_test_ball, 1'000'000'000 * ns, 30'000.0, false, 100, 1, 20.0},
    // chaingun s/m/l: CSV "fast/faster/fastest" -- same damage, strictly shorter cooldown per
    // size step. Rated small/medium/large, sustained (PLAN-weapons-rating-baseline): targets
    // 495/619/743 hp/s = 750 * 100/125/150% * 66%. flat_hit_damage 28/26/24.7 at 66.667/50/40ms
    // cooldowns -> (~5 + 28)/(~5 + 26)/(~5 + 24.7) * 15/20/25 rounds per second ~= 495/620/742
    // hp/s. PLAN-chaingun-mass-mortar-unique: same +2.00 flat_hit_damage compensation as the
    // pistol/shotgun (30.0/28.0/26.7) for the same k_chaingun_round mass drop (0.25kg -> 0.15kg)
    // at the same 833.33 m/s muzzle speed -- nominalShotDamage/nominalDps unchanged.
    {WeaponType::k_chaingun_s, "Chaingun S", SlotCategory::k_small,
     ProjectileKind::k_chaingun_round, 66'666'667 * ns, 833'333.33, true, 100, 1, 30.0, false,
     DamageProfile::k_sustained},
    {WeaponType::k_chaingun_m, "Chaingun M", SlotCategory::k_medium,
     ProjectileKind::k_chaingun_round, 50'000'000 * ns, 833'333.33, true, 100, 1, 28.0, false,
     DamageProfile::k_sustained},
    {WeaponType::k_chaingun_l, "Chaingun L", SlotCategory::k_large,
     ProjectileKind::k_chaingun_round, 40'000'000 * ns, 833'333.33, true, 100, 1, 26.7, false,
     DamageProfile::k_sustained},
    // disc launcher s/m/l: CSV "medium+/high-/high" dps at equal rate of fire -- same cooldown,
    // strictly increasing damage per size step. Rated small/medium/large, explosive
    // (PLAN-weapons-rating-baseline): the disc launcher S IS the rating rule's 100% baseline
    // (k_baseline_dps, 750 hp/s); M/L are 937/1125 hp/s by size alone. Numbers unchanged by this
    // plan.
    {WeaponType::k_disc_launcher_s, "Disc Launcher S", SlotCategory::k_small,
     ProjectileKind::k_disc, 666'666'667 * ns, 138'888.89, false, 100, 1, 0.0, false,
     DamageProfile::k_explosive},
    {WeaponType::k_disc_launcher_m, "Disc Launcher M", SlotCategory::k_medium,
     ProjectileKind::k_disc, 666'666'667 * ns, 138'888.89, false, 125, 1, 0.0, false,
     DamageProfile::k_explosive},
    {WeaponType::k_disc_launcher_l, "Disc Launcher L", SlotCategory::k_large,
     ProjectileKind::k_disc, 666'666'667 * ns, 138'888.89, false, 150, 1, 0.0, false,
     DamageProfile::k_explosive},
    // shuriken launcher s/m/l (PLAN-shuriken-launcher): CSV "shatters after 5[s] travel time",
    // public summary "does good direct-hit damage, but has no splash" -- flies exactly like the
    // disc (same 138'888.89 mm/s launch speed) but deals its damage only on a direct hit, no
    // splash at all. Rated small/medium/large, direct-impact (PLAN-weapons-rating-baseline):
    // targets 997.5/1246.875/1496.25 hp/s = 750 * 100/125/150% * 133%. 500ms cooldown (a hair
    // faster than the disc's 667ms, engineering: keeps the L row's per-hit damage under a full
    // light's 1000 hp -- CSV "no one-shotting"), damage_percent 100 (uniform -- unlike the disc,
    // the size ladder scales through flat_hit_damage instead), flat_hit_damage 498/623/748: the
    // kinetic term at 138.89 m/s and 4kg is ~2.2 hp, so nominalShotDamage ~= 500.2/625.2/750.2 and
    // nominalDps ~= 1000.4/1250.4/1500.4 hp/s, within weapon_rating_test's tolerance of the
    // targets above.
    {WeaponType::k_shuriken_launcher_s, "Shuriken Launcher S", SlotCategory::k_small,
     ProjectileKind::k_shuriken, 500'000'000 * ns, 138'888.89, false, 100, 1, 498.0, false,
     DamageProfile::k_direct_impact},
    {WeaponType::k_shuriken_launcher_m, "Shuriken Launcher M", SlotCategory::k_medium,
     ProjectileKind::k_shuriken, 500'000'000 * ns, 138'888.89, false, 100, 1, 623.0, false,
     DamageProfile::k_direct_impact},
    {WeaponType::k_shuriken_launcher_l, "Shuriken Launcher L", SlotCategory::k_large,
     ProjectileKind::k_shuriken, 500'000'000 * ns, 138'888.89, false, 100, 1, 748.0, false,
     DamageProfile::k_direct_impact},
    // impaler s/m/l (PLAN-impaler): CSV "fast burst/slow" -- a magazine-fed crossbow, automatic
    // true so holding fire empties the magazine at the 150ms burst interval (engineering), then
    // reloads for 1.5/2.0/2.5s (magazine 2/4/6, CSV). Rated small/medium/large, direct-impact
    // (PLAN-weapons-rating-baseline): targets 997.5/1246.875/1496.25 hp/s = 750 *
    // 100/125/150% * 133%. `nominalDps`'s magazine-cycle formula (physics/weapon_rating.hpp) rates
    // a full burst-then-reload cycle, not a single shot's own cooldown, so the flat_hit_damage
    // needed to hit each target is NOT the uniform 700 a per-shot rating would give -- 823.0/
    // 763.6/810.4 (damage_percent 100, uniform): at 104166.67 mm/s and 0.3kg the kinetic term is
    // ~0.094 hp, so nominalShotDamage ~= 823.09/763.69/810.49 and cycle_s = (magazine - 1) *
    // 0.15 + magazine_reload_s = 1.65/2.45/3.25s, giving nominalDps ~= 997.69/1246.95/1496.30
    // hp/s, within weapon_rating_test's tolerance of the targets above.
    {WeaponType::k_impaler_s, "Impaler S", SlotCategory::k_small, ProjectileKind::k_bolt,
     150'000'000 * ns, 104'166.67, true, 100, 1, 823.0, false, DamageProfile::k_direct_impact, 2,
     1'500'000'000 * ns},
    {WeaponType::k_impaler_m, "Impaler M", SlotCategory::k_medium, ProjectileKind::k_bolt,
     150'000'000 * ns, 104'166.67, true, 100, 1, 763.6, false, DamageProfile::k_direct_impact, 4,
     2'000'000'000 * ns},
    {WeaponType::k_impaler_l, "Impaler L", SlotCategory::k_large, ProjectileKind::k_bolt,
     150'000'000 * ns, 104'166.67, true, 100, 1, 810.4, false, DamageProfile::k_direct_impact, 6,
     2'500'000'000 * ns},
    // ex-tip impaler s/m/l (PLAN-impaler): same magazine/burst/reload shape as the impaler,
    // firing k_bolt_ex (small splash, explosion_peak_damage 400) instead. Rated small/medium/
    // large, explosive: targets 750/937.5/1125 hp/s, the same as the disc/grenade launcher's own.
    // flat_hit_damage 100 (CSV "small direct hit dmg") is a direct-hit-only bonus the exploding-
    // kind rating formula ignores (nominalShotDamage reads only the blast peak for an exploding
    // kind) -- only damage_percent 150/140/150 tunes the rating: nominalDps = magazine *
    // (400 * damage_percent / 100) / cycle_s ~= 727.3/914.3/1107.7 hp/s, within tolerance.
    {WeaponType::k_impaler_ex_s, "Ex-Tip Impaler S", SlotCategory::k_small,
     ProjectileKind::k_bolt_ex, 150'000'000 * ns, 104'166.67, true, 150, 1, 100.0, false,
     DamageProfile::k_explosive, 2, 1'500'000'000 * ns},
    {WeaponType::k_impaler_ex_m, "Ex-Tip Impaler M", SlotCategory::k_medium,
     ProjectileKind::k_bolt_ex, 150'000'000 * ns, 104'166.67, true, 140, 1, 100.0, false,
     DamageProfile::k_explosive, 4, 2'000'000'000 * ns},
    {WeaponType::k_impaler_ex_l, "Ex-Tip Impaler L", SlotCategory::k_large,
     ProjectileKind::k_bolt_ex, 150'000'000 * ns, 104'166.67, true, 150, 1, 100.0, false,
     DamageProfile::k_explosive, 6, 2'500'000'000 * ns},
    // grenade launcher s/m/l: CSV "medium-/medium/medium+"; public summary "rapid reload". Rated
    // small/medium/large, explosive (PLAN-weapons-rating-baseline): targets 750/937.5/1125 hp/s,
    // the same as the disc launcher's own (both explosive-profile). PLAN-night1-launcher-kinetic:
    // every launcher round became kinetic (grenadeSpecForFiredWeapon, projectile.cpp) -- half
    // damage, double rate of fire, DPS kept: 400ms -> 200ms cooldown (halved) for all three sizes;
    // damage_percent 100/125/150 -> 50/62/75 (M's 125 rounds down, per the Design's "odd
    // percentages round down" rule) -> 300 * 0.5/0.62/0.75 / 0.2 = 750/930/1125 hp/s -- M sits
    // 0.8% under its 937.5 target, well inside k_rating_tolerance (15%), so its cooldown is left
    // at the exact 200ms half rather than adjusted. Push is capped (see physics/grenade.hpp's
    // kineticImpulsePercent), no forced flag drop (FlagDropKind, events.hpp).
    {WeaponType::k_grenade_launcher_s, "Grenade Launcher S", SlotCategory::k_small,
     ProjectileKind::k_grenade, 200'000'000 * ns, 69'444.44, false, 50, 1, 0.0, false,
     DamageProfile::k_explosive},
    {WeaponType::k_grenade_launcher_m, "Grenade Launcher M", SlotCategory::k_medium,
     ProjectileKind::k_grenade, 200'000'000 * ns, 69'444.44, false, 62, 1, 0.0, false,
     DamageProfile::k_explosive},
    {WeaponType::k_grenade_launcher_l, "Grenade Launcher L", SlotCategory::k_large,
     ProjectileKind::k_grenade, 200'000'000 * ns, 69'444.44, false, 75, 1, 0.0, false,
     DamageProfile::k_explosive},
    // mortar: heavy/large only, PLAN-chaingun-mass-mortar-unique -- a unique weapon like the
    // railgun, exempt from the size x profile rating rule (ratingApplies(k_mortar) == false) and
    // free to sit on the developer's own hand-tuned numbers instead of the rated band. The
    // developer's tuning pass (commit c30b9b6) set the blast's own explosion_peak_damage to 1200
    // (MortarShell::explosionPeakDamage, projectile.hpp); this cooldown is the developer's own
    // 1.8s (2026-09-19), giving 1200 / 1.8 ~= 666.7 hp/s -- no rating target or deviation is
    // computed or shown for this row (loadout_stats.hpp still reads nominalDps for its dps
    // readout, same as the railgun).
    {WeaponType::k_mortar, "Mortar", SlotCategory::k_large, ProjectileKind::k_mortar,
     1'800'000'000 * ns, 100'000.0, false, 100, 1, 0.0, false, DamageProfile::k_alpha},
    // railgun (PLAN-arm-alternatives): arm-slot-exclusive (arm_only) -- cooldown 1.5s (draft
    // "1.5s with active reload"), speed 5000 m/s (draft "ultra fast": 50m/tick, nigh-hitscan).
    // flat_hit_damage 180: decision 1, 0.5 * 0.1kg * (5000 m/s)^2 * k_damage_per_joule ~= 72
    // kinetic + 180 flat ~= 252 hp, a four-hits-per-full-light finisher tier. Classified
    // direct-impact but exempt from the rating rule (PLAN-weapons-rating-baseline: a
    // pouch-limited arm weapon, ISSUES-tracked one-shot tier).
    {WeaponType::k_railgun, "Railgun", SlotCategory::k_small, ProjectileKind::k_rail_slug,
     1'500'000'000 * ns, 5'000'000.0, false, 100, 1, 180.0, true, DamageProfile::k_direct_impact},
    // shock lance (PLAN-night8-shock-lance): a second melee-slot occupant, neutral row like the
    // blade's own (pellets 0 -- resolveMeleeHits/melee_table.hpp own its actual reach/damage/
    // timing, not this row). ratingApplies excludes it (weapon_rating.hpp), like the blade.
    {WeaponType::k_shock_lance, "Shock Lance", SlotCategory::k_melee, ProjectileKind::k_test_ball,
     0 * ns, 0.0, false, 100, 0},
    // arm_throw: files under the melee slot category since every suit already satisfies k_melee
    // (the arm needs no slot of its own). fire_cooldown 300ms (PLAN-weapons-balance, draft: "throw
    // 3 grenades in rapid succession" -- spin-up k_arm_spinup_ns still applies per throw).
    // NEITHER this row NOR k_none below is a real melee-slot occupant despite carrying the same
    // SlotCategory::k_melee filler value -- a scan meant to enumerate actual melee-slot weapons
    // (e.g. a `loadout_N_melee` choice list, PLAN-night8-shock-lance) must exclude both by type,
    // not by `slot == SlotCategory::k_melee` alone.
    {WeaponType::k_arm_throw, "Arm", SlotCategory::k_melee, ProjectileKind::k_grenade,
     300'000'000 * ns, 41'666.67, false, 100, 1},
    // none: an empty slot -- never fired (validateLoadout never lets it reach step()'s fire path).
    // Also carries the SlotCategory::k_melee filler value -- see k_arm_throw's own comment above.
    {WeaponType::k_none, "(empty)", SlotCategory::k_melee, ProjectileKind::k_test_ball, 0 * ns, 0.0,
     false, 0, 0},
}};

/// \brief The catalogue row for `t`.
/// \pre `t` is a valid `WeaponType` (`static_cast<std::size_t>(t) < k_weapon_type_count`).
[[nodiscard]] constexpr WeaponSpec const& weaponSpec(WeaponType t) {
    return k_weapon_table[static_cast<std::size_t>(t)];
}

/// \brief Whether `t` is a magazine weapon (`weaponSpec(t).magazine > 0`) -- see
///   `physics/physics_world.hpp`'s `stepMagazine` for the per-tick rule this gates.
/// \pre `t` is a valid `WeaponType` (`static_cast<std::size_t>(t) < k_weapon_type_count`).
[[nodiscard]] constexpr bool hasMagazine(WeaponType t) { return weaponSpec(t).magazine > 0; }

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
        case WeaponType::k_ball_launcher:
            return "ball_launcher";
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
        case WeaponType::k_shuriken_launcher_s:
            return "shuriken_launcher_s";
        case WeaponType::k_shuriken_launcher_m:
            return "shuriken_launcher_m";
        case WeaponType::k_shuriken_launcher_l:
            return "shuriken_launcher_l";
        case WeaponType::k_impaler_s:
            return "impaler_s";
        case WeaponType::k_impaler_m:
            return "impaler_m";
        case WeaponType::k_impaler_l:
            return "impaler_l";
        case WeaponType::k_impaler_ex_s:
            return "impaler_ex_s";
        case WeaponType::k_impaler_ex_m:
            return "impaler_ex_m";
        case WeaponType::k_impaler_ex_l:
            return "impaler_ex_l";
        case WeaponType::k_grenade_launcher_s:
            return "grenade_launcher_s";
        case WeaponType::k_grenade_launcher_m:
            return "grenade_launcher_m";
        case WeaponType::k_grenade_launcher_l:
            return "grenade_launcher_l";
        case WeaponType::k_mortar:
            return "mortar";
        case WeaponType::k_railgun:
            return "railgun";
        case WeaponType::k_shock_lance:
            return "shock_lance";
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
/// \detail Linear scan over every row of `k_weapon_table` -- what the `loadouts` config domain's
///   read side (`app/loadout_config.hpp`'s `loadoutFromConfig`) round-trips a saved token through.
[[nodiscard]] constexpr WeaponType weaponFromConfigToken(std::string_view token) {
    for (WeaponSpec const& row : k_weapon_table) {
        if (weaponConfigToken(row.type) == token) return row.type;
    }
    return WeaponType::k_none;
}

/// \brief `t`'s family token: `weaponConfigToken(t)` with a trailing `_s`/`_m`/`_l` size suffix
///   removed (`k_disc_launcher_m` -> "disc_launcher", `k_chaingun_l` -> "chaingun"); every other
///   weapon is its own family (`k_pistol` -> "pistol", `k_arm_throw` -> "arm", `k_railgun` ->
///   "railgun"). What a crosshair file's `family:<token>` selector spells.
/// \pre `t` is a valid WeaponType other than `k_none` (`k_none` has no family).
[[nodiscard]] constexpr std::string_view weaponFamilyToken(WeaponType t) {
    switch (t) {
        case WeaponType::k_melee:
            return "melee";
        case WeaponType::k_pistol:
            return "pistol";
        case WeaponType::k_shotgun:
            return "shotgun";
        case WeaponType::k_thumper:
            return "thumper";
        case WeaponType::k_ball_launcher:
            return "ball_launcher";
        case WeaponType::k_chaingun_s:
        case WeaponType::k_chaingun_m:
        case WeaponType::k_chaingun_l:
            return "chaingun";
        case WeaponType::k_disc_launcher_s:
        case WeaponType::k_disc_launcher_m:
        case WeaponType::k_disc_launcher_l:
            return "disc_launcher";
        case WeaponType::k_shuriken_launcher_s:
        case WeaponType::k_shuriken_launcher_m:
        case WeaponType::k_shuriken_launcher_l:
            return "shuriken_launcher";
        case WeaponType::k_impaler_s:
        case WeaponType::k_impaler_m:
        case WeaponType::k_impaler_l:
            return "impaler";
        case WeaponType::k_impaler_ex_s:
        case WeaponType::k_impaler_ex_m:
        case WeaponType::k_impaler_ex_l:
            return "impaler_ex";
        case WeaponType::k_grenade_launcher_s:
        case WeaponType::k_grenade_launcher_m:
        case WeaponType::k_grenade_launcher_l:
            return "grenade_launcher";
        case WeaponType::k_mortar:
            return "mortar";
        case WeaponType::k_railgun:
            return "railgun";
        case WeaponType::k_shock_lance:
            return "shock_lance";
        case WeaponType::k_arm_throw:
            return "arm";
        case WeaponType::k_none:
            return "";
    }
    return "";
}

/// \brief The inverse of weaponConfigToken: the WeaponType whose config token equals `token`
///   exactly, std::nullopt for any other string. "none" maps to `k_none` (it IS a config token,
///   the loadouts domain stores it); callers that must exclude an empty slot check for it.
[[nodiscard]] constexpr std::optional<WeaponType> weaponTypeFromConfigToken(
    std::string_view token) {
    for (WeaponSpec const& row : k_weapon_table) {
        if (weaponConfigToken(row.type) == token) return row.type;
    }
    return std::nullopt;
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
