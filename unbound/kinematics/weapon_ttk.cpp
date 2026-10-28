#include "unbound/kinematics/weapon_ttk.hpp"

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
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {
namespace {

/// \brief Whole ticks covering `duration`: `ceil(duration / k_physics_tick_ns)`, 0 for a
///   non-positive duration. Pure.
std::int64_t ticksCovering(NanosecondI64 duration) {
    std::int64_t const nanoseconds = duration.numerical_value_in(ns);
    if (nanoseconds <= 0) return 0;
    return (nanoseconds + k_physics_tick_ns - 1) / k_physics_tick_ns;
}

/// \brief The hitpoint pool a fresh `suit` loses before dying: full shield plus full armor. Pure.
std::int64_t killPool(suit::SuitType suit) {
    return static_cast<std::int64_t>(k_shield_max_hitpoints) + suit::describe(suit).armor;
}

/// \brief The smallest n >= 1 with `n * per_hit >= pool`; 0 when `per_hit <= 0`. Pure.
std::int32_t hitsCovering(std::int64_t pool, std::int64_t per_hit) {
    if (per_hit <= 0) return 0;
    return static_cast<std::int32_t>(std::max<std::int64_t>(1, (pool + per_hit - 1) / per_hit));
}

}  // namespace

std::optional<DirectHit> directHit(weapon::WeaponType t) {
    if (!isSlotDamageRow(t) && t != weapon::WeaponType::k_railgun) return std::nullopt;
    weapon::WeaponDescription const& description = weapon::describe(t);
    DirectHit hit;
    hit.impact_hp = static_cast<std::int32_t>(
        std::max<long long>(1, std::llround(penetratingHitpoints(description.firing.hit_impulse))));
    hit.blast_hp = static_cast<std::int32_t>(std::llround(blastCentreHitpoints(t)));
    weapon::Fuse const* const fuse = extension<weapon::Fuse>(t);
    if (description.behavior == weapon::ImpactBehavior::k_sticky && fuse != nullptr) {
        hit.blast_delay = fuse->fuse_after_impact;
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
    std::size_t const rounds = std::max<std::size_t>(1, magazineRounds(t));
    std::int64_t const span = *shotTick(t, rounds) - *shotTick(t, 0);
    if (span <= 0) return 0.0;
    double const seconds = static_cast<double>(span * k_physics_tick_ns) * 1e-9;
    return static_cast<double>(shotHitpoints(t)) * static_cast<double>(rounds) / seconds;
}

std::int32_t hitsToKill(weapon::WeaponType t, suit::SuitType suit) {
    if (t == weapon::WeaponType::k_melee) {
        return hitsCovering(suit::describe(suit).armor, meleeHitArmorDamage(t));
    }
    if (!isSlotDamageRow(t) && t != weapon::WeaponType::k_railgun) return 0;
    return hitsCovering(killPool(suit), shotHitpoints(t));
}

std::optional<NanosecondI64> timeToKill(weapon::WeaponType t, suit::SuitType suit) {
    if (!isSlotDamageRow(t)) return std::nullopt;
    std::optional<DirectHit> const hit = directHit(t);
    std::int64_t const impact = static_cast<std::int64_t>(hit->pellets) * hit->impact_hp;
    std::int64_t const blast = static_cast<std::int64_t>(hit->pellets) * hit->blast_hp;
    std::int64_t const blast_ticks = ticksCovering(hit->blast_delay);
    std::int64_t const pool = killPool(suit);
    std::int32_t const shots = hitsToKill(t, suit);
    if (shots <= 0) return std::nullopt;
    std::map<std::int64_t, std::int64_t> damage_by_tick;
    std::int64_t const deadline = *shotTick(t, static_cast<std::size_t>(shots) - 1) + blast_ticks;
    for (std::size_t k = 0; *shotTick(t, k) <= deadline; ++k) {
        std::int64_t const tick = *shotTick(t, k);
        damage_by_tick[tick] += impact;
        if (blast > 0) damage_by_tick[tick + blast_ticks] += blast;
    }
    std::int64_t dealt = 0;
    for (auto const& [tick, damage] : damage_by_tick) {
        dealt += damage;
        if (dealt >= pool) return NanosecondI64{tick * k_physics_tick_ns * ns};
    }
    return std::nullopt;
}

}  // namespace unbound
