/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/direct_hit.hpp"

// One rule every weapon's nominal damage per second derives from --
// the disc launcher S is the 100% reference, a size factor and a damage-profile factor rate
// everything else. DATA/ALGORITHM leaf only: reads weapon::WeaponDescription/weapon::ProjectileType
// tables, never the simulation kernel; the rating test reads nominalDps.
namespace unbound {
inline namespace game {

/// \brief The disc launcher S's nominal dps, the 100% reference (500 hp per 0.6667s).
inline constexpr double k_baseline_dps = 750.0;

/// \brief Allowed relative deviation of a rated row's `nominalDps` from `targetDps`.
inline constexpr double k_rating_tolerance = 0.15;

/// \brief Size factor in percent, keyed by `weapon::WeaponCategoryType`: sidearm 75, small 100,
/// medium 125,
///   large 150, melee 0 (a melee row is never rated -- `ratingApplies` is false for `k_sword`).
[[nodiscard]] constexpr int sizeFactorPercent(weapon::WeaponCategoryType category) {
    switch (category) {
        case weapon::WeaponCategoryType::k_melee:
            return 0;
        case weapon::WeaponCategoryType::k_side_arm:
            return 75;
        case weapon::WeaponCategoryType::k_small:
            return 100;
        case weapon::WeaponCategoryType::k_medium:
            return 125;
        case weapon::WeaponCategoryType::k_large:
            return 150;
        default:
            return 0;
    }
}

/// \brief Damage-profile factor in percent: explosive 100, direct impact 133, sustained 66,
///   alpha 50.
[[nodiscard]] constexpr int profileFactorPercent(weapon::DamageProfile profile) {
    switch (profile) {
        case weapon::DamageProfile::k_explosive:
            return 100;
        case weapon::DamageProfile::k_direct_impact:
            return 133;
        case weapon::DamageProfile::k_sustained:
            return 66;
        case weapon::DamageProfile::k_alpha:
            return 50;
        default:  // k_none: an unrated row
            return 100;
    }
}

/// \brief Payload factor in percent: `weapon::PayloadType::k_impulse` 42 (an impulse weapon is
///   pure push: its centre damage is its push part alone), every other payload (including
///   `k_none` and `k_count`) 100.
[[nodiscard]] constexpr int payloadFactorPercent(weapon::PayloadType payload) {
    return payload == weapon::PayloadType::k_impulse ? 42 : 100;
}

/// \brief The rating rule's target nominal dps for a row of the given slot category, damage
///   profile and payload: `k_baseline_dps * sizeFactorPercent(category) / 100 *
///   profileFactorPercent(profile) / 100 * payloadFactorPercent(payload) / 100`. 0 whenever
///   `category == weapon::WeaponCategoryType::k_melee` (`sizeFactorPercent` is 0 there).
[[nodiscard]] constexpr double targetDps(weapon::WeaponCategoryType category,
                                         weapon::DamageProfile profile,
                                         weapon::PayloadType payload) {
    return k_baseline_dps * static_cast<double>(sizeFactorPercent(category)) / 100.0 *
           static_cast<double>(profileFactorPercent(profile)) / 100.0 *
           static_cast<double>(payloadFactorPercent(payload)) / 100.0;
}

/// \brief The hitpoints ONE projectile of `t` nominally deals. For an exploding row
///   (`yieldPropertiesForWeapon(t).has_explosion`), `blastCentreHitpoints(t)` (the direct-hit
///   extras a splash-driven row also carries are ignored -- the splash is the weapon's yield).
///   Otherwise `nominalDirectHitDemand(t)` (game/direct_hit.hpp), the nominal contact on the
///   nominal target at launch speed (a bounce for a row that `alwaysBouncesOffAgents`). 0 for a row
///   with `pellets == 0` (`k_sword`, `k_none`).
/// \pre `t` is a valid weapon::WeaponType (`static_cast<std::size_t>(t) <
/// toUnderlying(weapon::WeaponType::k_count)`).
/// \detail A continuous approximation: the value is not rounded to whole hitpoints as applied
///   damage is, which is fine for rating.
/// \todo ISSUE 26-09-16-10 Rating Doxygen, arm_only check and lance-vs-blade test
[[nodiscard]] constexpr double nominalShotDamage(weapon::WeaponType t) {
    weapon::WeaponDescription const& spec = weapon::describe(t);
    if (spec.firing.pellets == 0) return 0.0;
    if (yieldPropertiesForWeapon(spec.type).has_explosion) return blastCentreHitpoints(t);
    return nominalDirectHitDemand(t);
}

/// \brief The momentum ONE projectile of `t` nominally delivers to its target: for an exploding
///   row (`yieldPropertiesForWeapon(t).has_explosion`) its `weapon::Explosion::peak_impulse` (the
///   blast centre; zero if the row carries no `weapon::Explosion`); otherwise
///   `nominalDirectHitImpulse(t)` (game/direct_hit.hpp), the push of the nominal contact on the
///   nominal target at launch speed (a bounce for a row that `alwaysBouncesOffAgents`). Zero for a
///   row with `pellets == 0` (`k_sword`, `k_none`).
/// \pre `t` is a valid weapon::WeaponType (`static_cast<std::size_t>(t) <
/// toUnderlying(weapon::WeaponType::k_count)`).
/// \detail Twin of `nominalShotDamage` on the same branch. Pure, constexpr.
[[nodiscard]] constexpr MomentumF64 nominalShotImpulse(weapon::WeaponType t) {
    weapon::WeaponDescription const& spec = weapon::describe(t);
    if (spec.firing.pellets == 0) return 0.0 * kg * mm / s;
    if (yieldPropertiesForWeapon(spec.type).has_explosion) {
        weapon::Explosion const* const explosion = extension<weapon::Explosion>(t);
        return explosion == nullptr ? 0.0 * kg * mm / s : explosion->peak_impulse;
    }
    return nominalDirectHitImpulse(t);
}

/// \brief `t`'s nominal damage per second: `pellets * nominalShotDamage(t) * 1e9 /
///   fire_cooldown_ns`. 0 when `pellets == 0` or `fire_cooldown == 0`. For a magazine weapon
///   (`hasMagazine(t)`) this instead rates one full burst-then-reload cycle:
///   `magazine * nominalShotDamage(t) / cycle_s`, with `cycle_s = (magazine - 1) *
///   fire_cooldown_s + magazine_reload_s` -- the time to empty a full magazine at the burst
///   interval, then fully reload it.
/// \pre `t` is a valid weapon::WeaponType (`static_cast<std::size_t>(t) <
/// toUnderlying(weapon::WeaponType::k_count)`).
[[nodiscard]] constexpr double nominalDps(weapon::WeaponType t) {
    weapon::WeaponDescription const& spec = weapon::describe(t);
    if (spec.firing.pellets == 0 || spec.cooldown == 0 * ns) return 0.0;
    double const cooldown_ns = static_cast<double>(toNanos(spec.cooldown));
    if (magazineRounds(spec.type) > 0) {
        double const cooldown_s = cooldown_ns * 1e-9;
        double const reload_s = static_cast<double>(toNanos(magazineReload(spec.type))) * 1e-9;
        double const cycle_s =
            static_cast<double>(magazineRounds(spec.type) - 1) * cooldown_s + reload_s;
        if (cycle_s <= 0.0) return 0.0;
        return static_cast<double>(magazineRounds(spec.type)) * nominalShotDamage(t) / cycle_s;
    }
    return static_cast<double>(spec.firing.pellets) * nominalShotDamage(t) * 1e9 / cooldown_ns;
}

/// \brief Whether the rating rule holds `t`'s `nominalDps` to
/// `targetDps(weapon::describe(t).category,
///   weapon::describe(t).firing.profile, weapon::describe(t).payload)` within `k_rating_tolerance`.
///   False for `k_sword` (no projectile), `k_shock_baton` (the melee
///   slot's second occupant, no projectile either), `k_speed_lance` (the melee slot's third
///   occupant, no projectile either), `k_buckler` (the melee slot's fourth occupant, no projectile
///   either), `k_ball_launcher` (the tutorial's teaching
///   weapon), `k_railgun` (a pouch-limited arm weapon, its own one-shot tier), `k_mortar`
///   (a heavy-only unique weapon, hand-tuned, its own tier -- like the railgun), `k_boom_blaster`
///   (a heavy-only push weapon whose damage is its push part, hand-tuned, not rated), every arm
///   item
///   (`weapon::isArmItemWeapon`: throwables, grapple, protector, marker), `k_pistol` and
///   `k_revolver` (magazine sidearms, hand-tuned to `k_magazine_sidearm_target_dps`),
///   `k_impaler_xs` and `k_imploder_xs` (hand-tuned sidearms: they share the bolt's
///   damage and keep a slow reload, so they sit far below the size and profile band), and `k_none`
///   (an empty slot). True only for the shotgun, thumper, chaingun, disc, shuriken, impaler,
///   imploder and grenade launcher rows; a row not listed there is false.
/// \pre `t` is a valid weapon::WeaponType (`static_cast<std::size_t>(t) <
/// toUnderlying(weapon::WeaponType::k_count)`).
[[nodiscard]] constexpr bool ratingApplies(weapon::WeaponType t) {
    switch (t) {
        case weapon::WeaponType::k_sword:
        case weapon::WeaponType::k_shock_baton:
        case weapon::WeaponType::k_speed_lance:
        case weapon::WeaponType::k_buckler:
        case weapon::WeaponType::k_ball_launcher:
        case weapon::WeaponType::k_railgun:
        case weapon::WeaponType::k_mortar:
        case weapon::WeaponType::k_boom_blaster:
        default:  // arm items (throwables, grapple, protector)
        case weapon::WeaponType::k_pistol:
        case weapon::WeaponType::k_revolver:
        case weapon::WeaponType::k_impaler_xs:
        case weapon::WeaponType::k_imploder_xs:
        case weapon::WeaponType::k_none:
            return false;
        case weapon::WeaponType::k_shotgun:
        case weapon::WeaponType::k_thumper:
        case weapon::WeaponType::k_chaingun_s:
        case weapon::WeaponType::k_chaingun_m:
        case weapon::WeaponType::k_chaingun_l:
        case weapon::WeaponType::k_disc_launcher_s:
        case weapon::WeaponType::k_disc_launcher_m:
        case weapon::WeaponType::k_disc_launcher_l:
        case weapon::WeaponType::k_shuriken_launcher_s:
        case weapon::WeaponType::k_shuriken_launcher_m:
        case weapon::WeaponType::k_shuriken_launcher_l:
        case weapon::WeaponType::k_impaler_s:
        case weapon::WeaponType::k_impaler_m:
        case weapon::WeaponType::k_impaler_l:
        case weapon::WeaponType::k_imploder_s:
        case weapon::WeaponType::k_imploder_m:
        case weapon::WeaponType::k_imploder_l:
        case weapon::WeaponType::k_grenade_launcher_s:
        case weapon::WeaponType::k_grenade_launcher_m:
        case weapon::WeaponType::k_grenade_launcher_l:
            return true;
    }
    return true;
}

/// \brief The sustained damage rate (hp/s) the magazine side arms are tuned to: `nominalDps` of
///   `k_pistol` and of `k_revolver` lies within `k_magazine_sidearm_dps_tolerance` of it
///   (static_asserted below). Developer decision; not part of the rating rule (`ratingApplies` is
///   false for these rows).
inline constexpr double k_magazine_sidearm_target_dps = 314.5;

/// \brief Allowed relative deviation of a magazine side arm's `nominalDps` from
///   `k_magazine_sidearm_target_dps`.
inline constexpr double k_magazine_sidearm_dps_tolerance = 0.03;

/// \brief Whether `t`'s `nominalDps` lies within `k_magazine_sidearm_dps_tolerance` of
///   `k_magazine_sidearm_target_dps`: `|nominalDps(t) / k_magazine_sidearm_target_dps - 1| <=
///   k_magazine_sidearm_dps_tolerance`. True for `k_pistol` and `k_revolver` (static_asserted);
///   false for a row whose `nominalDps` is 0 (`k_none`, `k_sword`). Pure, constexpr.
/// \pre `t` is a valid weapon::WeaponType.
[[nodiscard]] constexpr bool magazineSidearmOnTarget(weapon::WeaponType t) {
    double const deviation = nominalDps(t) / k_magazine_sidearm_target_dps - 1.0;
    double const magnitude = deviation < 0.0 ? -deviation : deviation;
    return magnitude <= k_magazine_sidearm_dps_tolerance;
}

static_assert(magazineSidearmOnTarget(weapon::WeaponType::k_pistol),
              "the pistol keeps the magazine side arms' sustained damage rate");
static_assert(magazineSidearmOnTarget(weapon::WeaponType::k_revolver),
              "the revolver keeps the magazine side arms' sustained damage rate");

}  // namespace game
}  // namespace unbound
