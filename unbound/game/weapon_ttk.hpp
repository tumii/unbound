/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"

// What a weapon deals on direct hits under one reference condition: shooter and target at rest,
// impact damage at relative speed = launch_speed (point-blank; a fused row's drag-slowed speed at
// its arming range, see `armedImpactSpeed`), every pellet a centre-mass direct hit, the target
// spawned with full shield and armor, firing from a ready slot (full magazine, spin 0, cooldown 0,
// no switch) as a perfect refire: an automatic row's trigger held, a semi-automatic row's trigger
// pressed again on every tick the slot is ready (the sim fires a semi-automatic row only on a
// press), flight time excluded beyond a fused row's arming, in a free-heading world (no slice
// clamp; a clamped session projects the round onto its slice and can deal slightly less impact
// damage). Times are on the sim's tick grid (k_weapon_tick_ns). Pure functions of the weapon, suit,
// shield and damage tables; the info page reads them through tools/info_stats; weapon_ttk_sim_test
// proves them against stepWorld.
namespace unbound {

/// \brief The simulation tick the weapon schedules sit on: 10 ms. `//unbound/game` cannot reach
///   `k_physics_tick_ns`; physics pins the equality with a static_assert.
inline constexpr std::int64_t k_weapon_tick_ns = 10'000'000;

/// \brief What one pellet of a weapon deals on a centre-mass direct hit, split the way the sim
///   applies it.
struct DirectHit {
    std::int32_t impact_hp =
        0;  ///< the nominal direct hit (game/direct_hit.hpp) at `armedImpactSpeed`, on the hit tick
    std::int32_t blast_hp = 0;  ///< the blast at falloff 1; 0 for a row without weapon::Explosion
    NanosecondI64 impact_delay = 0 * ns;  ///< shot to hit: Fuse::arm_delay of a fused row, else 0.
                                          ///< The shortest flight at which the round can hit
                                          ///< armed; `impact_hp` ignores that flight's drag.
    NanosecondI64 blast_delay = 0 * ns;   ///< hit to blast: Fuse::fuse_after_impact of a sticky
                                          ///< row, else 0
    std::uint8_t pellets = 0;             ///< weapon::describe(t).firing.pellets
};

/// \brief Whole ticks covering `duration`: `ceil(duration / k_weapon_tick_ns)`, 0 for a
///   non-positive duration. Pure.
[[nodiscard]] std::int64_t ticksCovering(NanosecondI64 duration);

/// \brief The hitpoints a fresh `suit` loses before dying: `k_shield_max_hitpoints` plus
///   `suit::describe(suit).armor` (full shield, then full armor). Pure.
/// \pre `suit < suit::SuitType::k_count`.
[[nodiscard]] std::int64_t killHitpoints(suit::SuitType suit);

/// \brief Whether `t` is a slot row: category side arm, small, medium or large, and neither
///   `k_ball_launcher` nor `k_boom_blaster`. Pure, constexpr.
/// \pre `t < weapon::WeaponType::k_count`.
[[nodiscard]] constexpr bool isSlotDamageRow(weapon::WeaponType t) {
    if (t == weapon::WeaponType::k_ball_launcher || t == weapon::WeaponType::k_boom_blaster) {
        return false;
    }
    weapon::WeaponCategoryType const category = weapon::describe(t).category;
    return category == weapon::WeaponCategoryType::k_side_arm ||
           category == weapon::WeaponCategoryType::k_small ||
           category == weapon::WeaponCategoryType::k_medium ||
           category == weapon::WeaponCategoryType::k_large;
}

/// \brief The closing speed of a round of `t` on a target at rest at the earliest range it can
///   hit: `launch_speed` for a row without a `weapon::Fuse` arming delay; with `arm_delay` T > 0,
///   the launch speed v0 slowed by the projectile body's quadratic air drag k
///   (`describe(projectile(t)).air_drag`) over a level flight of T, `v0 / (1 + k * v0 * T)`
///   (gravity ignored). Pure.
/// \pre `t < weapon::WeaponType::k_count`.
[[nodiscard]] Speed armedImpactSpeed(weapon::WeaponType t);

/// \brief The direct hit of one pellet of `t`; empty unless `isSlotDamageRow(t)` or
///   `t == k_railgun`.
/// \detail `impact_hp` is the llround of the nominal contact on the nominal target (a light at
///   rest) at `armedImpactSpeed(t)`: `bounceContactDemand` for a row that
///   `alwaysBouncesOffAgents`, else `directHitDemand`, used for every suit; for an unfused row it
///   equals `llround(nominalDirectHitDemand(t))`. `blast_hp = llround(blastCentreHitpoints(t))`, 0
///   without an Explosion. With a `fuse = extension<weapon::Fuse>(t)`, `impact_delay` is
///   `fuse->arm_delay`, and `blast_delay` is `fuse->fuse_after_impact` when `describe(t).behavior
///   == k_sticky`, else 0; both 0 without a Fuse. A hit before arming bounces off, so a round with
///   an arming delay takes its timing from a target at exactly arming range, the earliest it can
///   hit: impact and blast land together on the arming tick, its impact slowed by air drag over
///   that flight (`armedImpactSpeed`). Falloff 1 holds because a centre-mass contact point lies
///   within `k_explosion_full_falloff_fraction` of R of the feet point for every suit (the leaf
///   test checks `sqrt(radius^2 + (height/2)^2) <= k_explosion_full_falloff_fraction
///   * R` for every modelled exploding row and suit). Pure.
/// \pre `t < weapon::WeaponType::k_count`.
[[nodiscard]] std::optional<DirectHit> directHit(weapon::WeaponType t);

/// \brief `pellets * (impact_hp + blast_hp)` of `directHit(t)`; 0 when that is empty. Pure.
/// \pre `t < weapon::WeaponType::k_count`.
[[nodiscard]] std::int32_t shotHitpoints(weapon::WeaponType t);

/// \brief The tick (counted from the first tick the trigger is pulled, index 0) on which shot `k`
///   (0-based) of `t` leaves under the file comment's perfect refire (automatic rows held,
///   semi-automatic rows pressed on every ready tick); empty unless `isSlotDamageRow(t)`.
/// \detail `offset(0) = max(0, ceil(weaponSpinup(t) / tick) - 1)`; `offset(k+1) - offset(k)` is
///   `1 + ceil(magazineReload(t) / tick)` when `magazineRounds(t) > 0` and
///   `(k + 1) % magazineRounds(t) == 0` (the shot that empties the magazine; the reload starts on
///   the next tick), else `ceil(describe(t).cooldown / tick)`; tick = k_weapon_tick_ns. So the
///   schedule is periodic with period `magazineRounds(t)` shots for a magazine row and evenly
///   spaced otherwise. Pure.
/// \pre `t < weapon::WeaponType::k_count`.
[[nodiscard]] std::optional<std::int64_t> shotTick(weapon::WeaponType t, std::size_t k);

/// \brief `t`'s sustained damage per second on direct hits, reloads included:
///   `shotHitpoints(t) * N / ((shotTick(t, N) - shotTick(t, 0)) * tick in s)` with
///   `N = magazineRounds(t)` for a magazine row, 1 otherwise; 0 unless `isSlotDamageRow(t)`. Pure.
/// \pre `t < weapon::WeaponType::k_count`.
[[nodiscard]] double sustainedDps(weapon::WeaponType t);

/// \brief `t`'s sustained damage per second from its blasts alone, reloads included: as
///   `sustainedDps`, with `pellets * blast_hp` per shot in place of `shotHitpoints(t)`.
/// \detail 0 for a row without a blast, and 0 unless `isSlotDamageRow(t)`. Always at most
///   `sustainedDps(t)`; equal to it only for a row with `impact_hp == 0`. Pure.
/// \pre `t < weapon::WeaponType::k_count`.
[[nodiscard]] double sustainedSplashDps(weapon::WeaponType t);

/// \brief The whole number every readout shows for the DPS value `dps`: `std::llround`, so an
///   exact tie rounds half away from zero (562.5 shows 563). Every readout goes through this one
///   rule. Pure.
[[nodiscard]] std::int64_t shownDps(double dps);

/// \brief The number of shots (for `k_sword`, swings) that kill a fresh `suit`.
/// \detail For `isSlotDamageRow(t)` or `t == k_railgun`: walks shots in order on a full shield and
///   full armor, applying each shot's `pellets` impacts and then its `pellets` blasts as separate
///   instances through `splitArmorHit` with the suit's `armor_damage_reduction`; the result is the
///   count of shots when armor reaches 0. With a reduction of 0 that is the smallest n >= 1 with
///   `n * shotHitpoints(t) >= killHitpoints(suit)`. For `k_sword`: the smallest n >= 1 with
///   `n * reducedArmorDamage(meleeHitArmorDamage(k_sword), reduction) >= armor` (melee bypasses the
///   shield). 0 for every other row, `k_shock_baton` included (its shock term depends on the
///   target's energy) and `k_speed_lance` included (the lance row's hit damage is not counted as
///   a fixed per-hit amount) and `k_buckler` included (it deals no damage), and when no instance of
///   `t` exceeds the reduction. Pure.
/// \pre `t < weapon::WeaponType::k_count`; `suit < suit::SuitType::k_count`.
[[nodiscard]] std::int32_t hitsToKill(weapon::WeaponType t, suit::SuitType suit);

/// \brief The first tick on which a target with `shield` and `armor` reaches armor 0 under the
///   shots of `shot_ticks`, each dealing `hit`; empty when `shot_ticks` has fewer than two entries,
///   `shot_ticks.back() <= shot_ticks.front()`, `hit.pellets == 0`, or neither `hit.impact_hp` nor
///   `hit.blast_hp` exceeds `reduction`.
/// \detail `shot_ticks` is one period of the schedule plus the first tick of the next: with
///   `N = shot_ticks.size() - 1`, shot k leaves on
///   `shot_ticks[k % N] + (k / N) * (shot_ticks[N] - shot_ticks[0])`. Shot k's `pellets` impacts of
///   `impact_hp` land on its tick plus `ticksCovering(hit.impact_delay)`, and, when
///   `blast_hp > 0`, its `pellets` blasts of `blast_hp` land `ticksCovering(hit.blast_delay)`
///   after those; within one tick all impacts before all blasts. Every instance goes through
///   `splitArmorHit` with `reduction` on the shield left, its armor demand coming off armor. The
///   walk has no cut-off: it runs until armor reaches 0, which it does because the shield is
///   finite and, once it is empty, every instance above `reduction` demands armor. Pure.
/// \pre `shot_ticks` is non-decreasing; `shield >= 0`, `armor > 0`, `reduction >= 0`.
[[nodiscard]] std::optional<std::int64_t> killTick(std::span<std::int64_t const> shot_ticks,
                                                   DirectHit const& hit, std::int32_t shield,
                                                   std::int32_t armor, std::int32_t reduction);

/// \brief Time from the first tick the trigger is pulled until a fresh `suit` dies to `t`, flight
///   excluded beyond the row's `impact_delay`; empty unless `hitsToKill(t, suit) > 0` and either
///   `isSlotDamageRow(t)` or `t == k_sword`.
/// \detail For a slot row: `killTick` times the tick, on the schedule of `shotTick(t, k)` for
///   `k` in `0..max(1, magazineRounds(t))`, with `directHit(t)`, a full shield
///   (`k_shield_max_hitpoints`), the suit's full armor and its `armor_damage_reduction`. Without a
///   blast delay the timed order is `hitsToKill`'s walk at any reduction, so the result is
///   `(shotTick(t, hitsToKill(t, suit) - 1) + ceil(impact_delay / tick)) * tick`. With one,
///   impacts of later shots can land before earlier blasts, which can move which instance
///   straddles the shield, so the killing shot can differ from the `hitsToKill`-th.
///   For `k_sword`:
///   `(hitsToKill(k_sword, suit) - 1) * ceil(meleeCooldown(k_sword) / tick) * tick`, the first
///   swing landing on tick 0 and the shield ignored. Empty for `k_shock_baton`, `k_speed_lance` (no
///   fixed per-hit amount, as in `hitsToKill`), `k_buckler` (deals no damage) and `k_railgun`.
///   Shield regeneration never enters: for every slot row the longest gap between two consecutive
///   damage events is below `k_shield_regen_delay` (the leaf test checks it). Pure.
/// \pre `t < weapon::WeaponType::k_count`; `suit < suit::SuitType::k_count`.
[[nodiscard]] std::optional<NanosecondI64> timeToKill(weapon::WeaponType t, suit::SuitType suit);

}  // namespace unbound
