#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "unbound/common/weapon/impact_behaviors.hpp"
#include "unbound/common/weapon/payloads.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {

/// \brief The behaviors an arm grenade/mine may have (`GrenadeSpec::chassis`), per
///   "csvs/unbound - numbers - weapons.csv"'s grenade chassis rows, in loadout-screen order:
///   `k_impact` explodes on its first surface or agent contact and never bounces; `k_bouncy`
///   bounces normally for a window, then detonates on its next impact; `k_sticky` sticks to the
///   first surface it touches and detonates a fixed time after that; `k_hover` (a mine) settles (in
///   flight or on contact -- CSV "also mid-air") and converts into a `DeployableKind::k_mine`
///   deployable the tick it settles (physics/deployable_step.hpp's `mineFromProjectile`);
///   `k_placed` (a ground mine) is placed by the arm within reach, never flies (see `armPlaces`,
///   physics/weapon.hpp) -- it becomes the same `k_mine` deployable directly, without ever existing
///   as a projectile. See `chassisProperties` (projectile.hpp) for each flying behavior's timing,
///   and `stepProjectile`/`resolveProjectileCollisions` for where the behaviour itself lives.
inline constexpr std::array k_grenade_behaviors{
    weapon::ImpactBehavior::k_impact, weapon::ImpactBehavior::k_bouncy,
    weapon::ImpactBehavior::k_sticky, weapon::ImpactBehavior::k_hover,
    weapon::ImpactBehavior::k_placed};

/// \brief Whether `behavior` is one of `k_grenade_behaviors` -- what loadout validation accepts.
[[nodiscard]] constexpr bool isGrenadeBehavior(weapon::ImpactBehavior behavior) {
    for (weapon::ImpactBehavior const b : k_grenade_behaviors) {
        if (b == behavior) return true;
    }
    return false;
}

/// \brief The payloads an arm grenade/mine may carry (`GrenadeSpec::payload`), in loadout-screen
///   order: `k_explosive` is pure damage; `k_impulse` halves the damage and boosts the push (a
///   THROWN one's push is its own `weapon::Explosion::push` and its direct hit "concs" a carried
///   flag away, a FIRED one -- thumper, grenade launcher -- takes its push from its own
///   `weapon::Explosion::push`, and never forces a flag drop); `k_shock` deals energy-proportional
///   damage plus overcharge (`physics/shock.hpp`) and its thrown direct hit drops a carried flag in
///   place. See `unbound/common/weapon/payloads.hpp`.
inline constexpr std::array k_grenade_payloads{
    weapon::PayloadType::k_explosive, weapon::PayloadType::k_impulse, weapon::PayloadType::k_shock};

/// \brief Whether `payload` is one of `k_grenade_payloads` -- what loadout validation accepts.
[[nodiscard]] constexpr bool isGrenadePayload(weapon::PayloadType payload) {
    for (weapon::PayloadType const p : k_grenade_payloads) {
        if (p == payload) return true;
    }
    return false;
}

/// \brief One modular grenade: a chassis (impact behaviour) plus a payload (damage/impulse
///   profile), freely combinable per the CSV ("grenades have some different payloads and some
///   different types, freely combinable"). Defaults to `{k_bouncy, k_explosive}` -- today's plain
///   grenade.
struct GrenadeSpec {
    weapon::ImpactBehavior chassis = weapon::ImpactBehavior::k_bouncy;
    weapon::PayloadType payload = weapon::PayloadType::k_explosive;
};

/// \brief `weapon::armThrowWeapon(spec.chassis, spec.payload)`.
[[nodiscard]] constexpr weapon::WeaponType armThrowWeapon(GrenadeSpec spec) {
    return weapon::armThrowWeapon(spec.chassis, spec.payload);
}

/// \brief The grenade behavior named `name` (`weapon::name`, e.g. "mine"), or the default
///   (`k_bouncy`) for a name that is no grenade behavior -- what the `loadouts` config domain's
///   `loadout_N_grenade_chassis` field reads back.
[[nodiscard]] constexpr weapon::ImpactBehavior grenadeBehaviorFromName(std::string_view name) {
    std::optional<weapon::ImpactBehavior> const behavior = weapon::impactBehaviorFromName(name);
    return behavior && isGrenadeBehavior(*behavior) ? *behavior : weapon::ImpactBehavior::k_bouncy;
}

/// \brief The grenade payload named `name` (`weapon::name`, e.g. "impulse"), or the default
///   (`k_explosive`) for a name that is no grenade payload -- what the `loadouts` config domain's
///   `loadout_N_grenade_payload` field reads back.
[[nodiscard]] constexpr weapon::PayloadType grenadePayloadFromName(std::string_view name) {
    std::optional<weapon::PayloadType> const payload = weapon::payloadFromName(name);
    return payload && isGrenadePayload(*payload) ? *payload : weapon::PayloadType::k_explosive;
}

/// \brief The motion regime of a projectile: `k_free` is ordinary flight (gravity/drag/bounce);
///   `k_stuck` is a sticky grenade after it has stuck to a surface (no motion, no gravity, counting
///   down `ProjectileState::armed_remaining_ns` to detonation); `k_hover` is a mine the tick it
///   settles (no motion, no gravity) -- transient: `stepWorld` converts any such projectile into a
///   `k_mine` deployable before the tick ends (physics/deployable_step.hpp's `mineFromProjectile`),
///   so no `k_hover` projectile ever survives a `stepWorld` call or rides the wire.
enum class ProjectileMotion : std::uint8_t {
    k_free,
    k_stuck,
    k_hover,
};

/// \brief Number of `ProjectileMotion` values -- the wire-decode range check (sync/serialization)
///   rejects any raw byte at/past this.
inline constexpr std::size_t k_projectile_motion_count = 3;

}  // namespace unbound
