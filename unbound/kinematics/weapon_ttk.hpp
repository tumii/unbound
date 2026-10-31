#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"

// What a weapon deals on direct hits under one reference condition: shooter and target at rest,
// point-blank (relative speed = launch_speed), every pellet a centre-mass direct hit, the target
// spawned with full shield and armor, firing from a ready slot (full magazine, spin 0, cooldown 0,
// no switch) as a perfect refire: an automatic row's trigger held, a semi-automatic row's trigger
// pressed again on every tick the slot is ready (the sim fires a semi-automatic row only on a
// press), flight time excluded, in a free-heading world (no slice clamp; a clamped session
// projects the round onto its slice and can deal slightly less impact damage). Times are on the
// sim's tick grid
// (k_physics_tick_ns). Pure functions of the weapon, suit, shield and damage tables; the info page
// reads them through tools/info_stats; weapon_ttk_sim_test proves them against stepWorld.
// ISSUE 26-10-28-10 Time to kill is not modelled for mortar at arming range, melee swings and the
// railgun pouch
namespace unbound {

/// \brief What one pellet of a weapon deals on a centre-mass direct hit, split the way the sim
///   applies it.
struct DirectHit {
    std::int32_t impact_hp = 0;  ///< the penetrating hit, applied on the hit tick
    std::int32_t blast_hp = 0;   ///< the blast at falloff 1; 0 for a row without weapon::Explosion
    NanosecondI64 blast_delay = 0 * ns;  ///< hit to blast: the larger of Fuse::fuse_after_impact
                                         ///< of a sticky row and Fuse::arm_delay of any fused
                                         ///< row; 0 without a Fuse
    std::uint8_t pellets = 0;            ///< weapon::describe(t).firing.pellets
};

/// \brief Whole ticks covering `duration`: `ceil(duration / k_physics_tick_ns)`, 0 for a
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

/// \brief The direct hit of one pellet of `t`; empty unless `isSlotDamageRow(t)` or
///   `t == k_railgun`.
/// \detail `impact_hp = max(1, llround(penetratingHitpoints(describe(t).firing.hit_impulse)))`
///   (projectileImpactDamage at relative speed = launch_speed; an exploding row with
///   hit_impulse 0 gets the 1-hp floor). `blast_hp = llround(blastCentreHitpoints(t))`, 0 without
///   an Explosion. With a `fuse = extension<weapon::Fuse>(t)`, `blast_delay` is
///   `max(fuse->arm_delay, fuse->fuse_after_impact)` when `describe(t).behavior == k_sticky` and
///   `fuse->arm_delay` otherwise; 0 without a Fuse. The arming delay models a round that reaches
///   the target at launch (flight time excluded): its impact lands at once and its blast when it
///   arms. Falloff 1 holds because a centre-mass contact point lies within
///   `k_explosion_full_falloff_fraction` of R of the feet point for every suit (the leaf test
///   checks `sqrt(radius^2 + (height/2)^2) <= k_explosion_full_falloff_fraction * R` for every
///   modelled exploding row and suit). Pure.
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
///   the next tick), else `ceil(describe(t).cooldown / tick)`; tick = k_physics_tick_ns. So the
///   schedule is periodic with period `magazineRounds(t)` shots for a magazine row and evenly
///   spaced otherwise. Pure.
/// \pre `t < weapon::WeaponType::k_count`.
[[nodiscard]] std::optional<std::int64_t> shotTick(weapon::WeaponType t, std::size_t k);

/// \brief `t`'s sustained damage per second on direct hits, reloads included:
///   `shotHitpoints(t) * N / ((shotTick(t, N) - shotTick(t, 0)) * tick in s)` with
///   `N = magazineRounds(t)` for a magazine row, 1 otherwise; 0 unless `isSlotDamageRow(t)`. Pure.
/// \pre `t < weapon::WeaponType::k_count`.
[[nodiscard]] double sustainedDps(weapon::WeaponType t);

/// \brief The number of hits that kill a fresh `suit`.
/// \detail For `isSlotDamageRow(t)` or `t == k_railgun`: the smallest n >= 1 with
///   `n * shotHitpoints(t) >= k_shield_max_hitpoints + suit::describe(suit).armor` (shield first,
///   overflow to armor; a shot counts with all its pellets and its blast). For `k_melee`: the
///   smallest n >= 1 with `n * meleeHitArmorDamage(k_melee) >= suit::describe(suit).armor` (melee
///   bypasses the shield). 0 for every other row, `k_shock_lance` included (its shock term
///   depends on the target's energy). Pure.
/// \pre `t < weapon::WeaponType::k_count`; `suit < suit::SuitType::k_count`.
[[nodiscard]] std::int32_t hitsToKill(weapon::WeaponType t, suit::SuitType suit);

/// \brief Time from the first tick the trigger is pulled until a fresh `suit` dies to `t`, flight
/// excluded;
///   empty unless `isSlotDamageRow(t)`.
/// \detail Shot k deals `pellets * impact_hp` on tick `shotTick(t, k)` and, when `blast_hp > 0`,
///   `pellets * blast_hp` on tick `shotTick(t, k) + ceil(blast_delay / tick)`. The result is
///   (first tick on which the cumulative damage reaches `k_shield_max_hitpoints +
///   suit::describe(suit).armor`) * tick. Hence: without a blast delay it equals
///   `shotTick(t, hitsToKill(t, suit) - 1) * tick`; with one it is at most
///   `(shotTick(t, hitsToKill - 1) + ceil(blast_delay / tick)) * tick`, because impacts of later
///   shots can land before earlier blasts. Shield regeneration never enters: for every slot row
///   the longest gap between two consecutive damage events is below `k_shield_regen_delay` (the
///   leaf test checks it). Pure.
/// \pre `t < weapon::WeaponType::k_count`; `suit < suit::SuitType::k_count`.
[[nodiscard]] std::optional<NanosecondI64> timeToKill(weapon::WeaponType t, suit::SuitType suit);

}  // namespace unbound
