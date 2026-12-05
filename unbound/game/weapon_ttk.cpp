/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/weapon_ttk.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>

#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/impact_behavior.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/armor_hit.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/direct_hit.hpp"
#include "unbound/game/shield.hpp"

namespace unbound {
namespace {

/// \brief The smallest n >= 1 with `n * per_hit >= pool`; 0 when `per_hit <= 0`. Pure.
std::int32_t hitsCovering(std::int64_t pool, std::int64_t per_hit) {
    if (per_hit <= 0) return 0;
    return static_cast<std::int32_t>(std::max<std::int64_t>(1, (pool + per_hit - 1) / per_hit));
}

/// \brief The shield and armor a fresh target has left while a kill is walked.
struct FreshTarget {
    std::int32_t shield = 0;
    std::int32_t armor = 0;

    /// \brief Applies `count` separate instances of `damage` through `splitArmorHit`; `armor` may
    ///   fall below 0.
    void take(std::int32_t damage, std::int32_t count, std::int32_t reduction) {
        for (std::int32_t i = 0; i < count; ++i) {
            ArmorHit const split = splitArmorHit(shield, damage, reduction);
            shield -= split.shield_absorbed;
            armor -= split.armor_demand;
        }
    }
};

/// \brief How many instances land on one tick.
struct TickInstances {
    std::int32_t impacts = 0;
    std::int32_t blasts = 0;
};

/// \brief `shot_hp` per shot of `t` as a rate over `t`'s full firing cycle, reloads included; 0 for
///   a cycle of no ticks.
/// \pre `isSlotDamageRow(t)`.
double perSecondOverCycle(weapon::WeaponType t, std::int32_t shot_hp) {
    std::size_t const rounds = std::max<std::size_t>(1, magazineRounds(t));
    std::int64_t const span = *shotTick(t, rounds) - *shotTick(t, 0);
    if (span <= 0) return 0.0;
    double const seconds = static_cast<double>(span * k_weapon_tick_ns) * 1e-9;
    return static_cast<double>(shot_hp) * static_cast<double>(rounds) / seconds;
}

}  // namespace

std::int64_t ticksCovering(NanosecondI64 duration) {
    std::int64_t const nanoseconds = duration.numerical_value_in(ns);
    if (nanoseconds <= 0) return 0;
    return (nanoseconds + k_weapon_tick_ns - 1) / k_weapon_tick_ns;
}

std::int64_t killHitpoints(suit::SuitType suit) {
    return static_cast<std::int64_t>(k_shield_max_hitpoints) + suit::describe(suit).armor;
}

std::optional<DirectHit> directHit(weapon::WeaponType t) {
    if (!isSlotDamageRow(t) && t != weapon::WeaponType::k_railgun) return std::nullopt;
    weapon::WeaponDescription const& description = weapon::describe(t);
    DirectHit hit;
    hit.impact_hp = static_cast<std::int32_t>(std::llround(nominalDirectHitDemand(t)));
    hit.blast_hp = static_cast<std::int32_t>(std::llround(blastCentreHitpoints(t)));
    weapon::Fuse const* const fuse = extension<weapon::Fuse>(t);
    if (fuse != nullptr) {
        hit.impact_delay = fuse->arm_delay;
        if (description.behavior == weapon::ImpactBehavior::k_sticky) {
            hit.blast_delay = fuse->fuse_after_impact;
        }
    }
    hit.pellets = description.firing.pellets;
    return hit;
}

std::int32_t shotHitpoints(weapon::WeaponType t) {
    std::optional<DirectHit> const hit = directHit(t);
    if (!hit) return 0;
    return static_cast<std::int32_t>(hit->pellets) * (hit->impact_hp + hit->blast_hp);
}

std::optional<std::int64_t> shotTick(weapon::WeaponType t, std::size_t k) {
    if (!isSlotDamageRow(t)) return std::nullopt;
    std::int64_t const first = std::max<std::int64_t>(0, ticksCovering(weaponSpinup(t)) - 1);
    std::int64_t const interval = ticksCovering(weapon::describe(t).cooldown);
    std::size_t const rounds = magazineRounds(t);
    if (rounds == 0) return first + static_cast<std::int64_t>(k) * interval;
    std::int64_t const cycle =
        static_cast<std::int64_t>(rounds - 1) * interval + 1 + ticksCovering(magazineReload(t));
    return first + static_cast<std::int64_t>(k / rounds) * cycle +
           static_cast<std::int64_t>(k % rounds) * interval;
}

double sustainedDps(weapon::WeaponType t) {
    if (!isSlotDamageRow(t)) return 0.0;
    return perSecondOverCycle(t, shotHitpoints(t));
}

double sustainedSplashDps(weapon::WeaponType t) {
    if (!isSlotDamageRow(t)) return 0.0;
    DirectHit const hit = *directHit(t);
    return perSecondOverCycle(t, static_cast<std::int32_t>(hit.pellets) * hit.blast_hp);
}

std::int64_t shownDps(double dps) { return std::llround(dps); }

std::int32_t hitsToKill(weapon::WeaponType t, suit::SuitType suit) {
    suit::SuitDescription const& row = suit::describe(suit);
    std::int32_t const reduction = row.armor_damage_reduction;
    if (t == weapon::WeaponType::k_sword) {
        return hitsCovering(row.armor, reducedArmorDamage(meleeHitArmorDamage(t), reduction));
    }
    std::optional<DirectHit> const hit = directHit(t);
    if (!hit || hit->pellets == 0 || std::max(hit->impact_hp, hit->blast_hp) <= reduction) return 0;
    FreshTarget target{k_shield_max_hitpoints, row.armor};
    std::int32_t shots = 0;
    while (target.armor > 0) {
        ++shots;
        target.take(hit->impact_hp, hit->pellets, reduction);
        target.take(hit->blast_hp, hit->pellets, reduction);
    }
    return shots;
}

std::optional<NanosecondI64> timeToKill(weapon::WeaponType t, suit::SuitType suit) {
    std::int32_t const shots = hitsToKill(t, suit);
    if (shots <= 0) return std::nullopt;
    if (t == weapon::WeaponType::k_sword) {
        return NanosecondI64{(shots - 1) * ticksCovering(meleeCooldown(t)) * k_weapon_tick_ns * ns};
    }
    if (!isSlotDamageRow(t)) return std::nullopt;
    std::optional<DirectHit> const hit = directHit(t);
    std::int64_t const blast_ticks = ticksCovering(hit->blast_delay);
    std::int64_t const impact_ticks = ticksCovering(hit->impact_delay);
    std::int64_t const deadline =
        *shotTick(t, static_cast<std::size_t>(shots)) + impact_ticks + blast_ticks;
    std::map<std::int64_t, TickInstances> instances_by_tick;
    for (std::size_t k = 0; *shotTick(t, k) + impact_ticks <= deadline; ++k) {
        std::int64_t const tick = *shotTick(t, k) + impact_ticks;
        instances_by_tick[tick].impacts += hit->pellets;
        if (hit->blast_hp > 0) instances_by_tick[tick + blast_ticks].blasts += hit->pellets;
    }
    suit::SuitDescription const& row = suit::describe(suit);
    FreshTarget target{k_shield_max_hitpoints, row.armor};
    for (auto const& [tick, instances] : instances_by_tick) {
        target.take(hit->impact_hp, instances.impacts, row.armor_damage_reduction);
        target.take(hit->blast_hp, instances.blasts, row.armor_damage_reduction);
        if (target.armor <= 0) return NanosecondI64{tick * k_weapon_tick_ns * ns};
    }
    return std::nullopt;
}

}  // namespace unbound
