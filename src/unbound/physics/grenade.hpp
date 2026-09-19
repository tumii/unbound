#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace unbound {

/// \brief The five grenade chassis behaviors, per "csvs/unbound - numbers - weapons.csv"'s grenade
///   chassis rows: `k_impact` explodes on its first surface or agent contact and never bounces;
///   `k_bouncy` bounces normally for a window, then detonates on its next impact (today's
///   behaviour, unchanged); `k_sticky` sticks to the first surface it touches and detonates a fixed
///   time after that; `k_mine` settles (in flight or on contact -- CSV "also mid-air") and converts
///   into a `DeployableKind::k_mine` deployable the tick it settles (physics/deployable_step.hpp's
///   `mineFromProjectile`); `k_ground_mine` is placed by the arm within reach, never flies (see
///   `armPlaces`, physics/weapon.hpp) -- it becomes the same `k_mine` deployable directly, without
///   ever existing as a projectile. See `chassisProperties` (projectile.hpp) for each flying
///   chassis's timing, and `stepProjectile`/`resolveProjectileCollisions` for where the behaviour
///   itself lives.
enum class GrenadeChassis : std::uint8_t {
    k_impact,
    k_bouncy,
    k_sticky,
    k_mine,
    k_ground_mine,
};

/// \brief The three grenade payloads, per the CSV's grenade payload rows: `k_explosive` is pure
///   damage at the chassis/weapon's own numbers; `k_kinetic` halves the damage and doubles the
///   impulse (knockback), and its direct hit "concs" a carried flag away (see
///   `ProjectileState::payload`'s own comment, `Explosion::impulse_percent` and
///   `physics/events.hpp`'s `FlagDropKind`); `k_shock` (PLAN-shock-payload-flag-drop) replaces the
///   ordinary damage figure with an energy-proportional hit that also suspends the target's energy
///   regeneration for a short window ("overcharge" -- see `physics/shock.hpp`'s
///   `shockHitpoints`/`k_shock_overcharge_ns`), leaves `damage_percent` unscaled, and its direct
///   hit drops a carried flag in place rather than conc'ing it away.
enum class GrenadePayload : std::uint8_t {
    k_explosive,
    k_kinetic,
    k_shock,
};

/// \brief Number of `GrenadeChassis` values -- the wire-decode range check (sync/serialization)
///   rejects any raw byte at/past this.
inline constexpr std::size_t k_grenade_chassis_count = 5;
/// \brief Number of `GrenadePayload` values -- the wire-decode range check (sync/serialization)
///   rejects any raw byte at/past this.
inline constexpr std::size_t k_grenade_payload_count = 3;

/// \brief One modular grenade: a chassis (impact behaviour) plus a payload (damage/impulse
///   profile), freely combinable per the CSV ("grenades have some different payloads and some
///   different types, freely combinable"). Defaults to `{k_bouncy, k_explosive}` -- today's plain
///   grenade.
struct GrenadeSpec {
    GrenadeChassis chassis = GrenadeChassis::k_bouncy;
    GrenadePayload payload = GrenadePayload::k_explosive;
};

/// \brief `chassis`'s lowercase config token ("impact"/"bouncy"/"sticky"/"mine") -- what the
///   `loadouts` config domain's `loadout_N_grenade_chassis` field stores on disk.
[[nodiscard]] constexpr std::string_view grenadeChassisToken(GrenadeChassis chassis) {
    switch (chassis) {
        case GrenadeChassis::k_impact:
            return "impact";
        case GrenadeChassis::k_bouncy:
            return "bouncy";
        case GrenadeChassis::k_sticky:
            return "sticky";
        case GrenadeChassis::k_mine:
            return "mine";
        case GrenadeChassis::k_ground_mine:
            return "ground_mine";
    }
    return "bouncy";
}

/// \brief The inverse of `grenadeChassisToken`: the `GrenadeChassis` whose token equals `token`, or
///   the default (`k_bouncy`) for an unrecognized token.
[[nodiscard]] constexpr GrenadeChassis grenadeChassisFromToken(std::string_view token) {
    if (token == "impact") return GrenadeChassis::k_impact;
    if (token == "sticky") return GrenadeChassis::k_sticky;
    if (token == "mine") return GrenadeChassis::k_mine;
    if (token == "ground_mine") return GrenadeChassis::k_ground_mine;
    return GrenadeChassis::k_bouncy;
}

/// \brief `chassis`'s capitalized display name ("Impact"/"Bouncy"/"Sticky"/"Mine"/"Ground Mine")
///   -- what a screen or HUD text shows a player, as opposed to `grenadeChassisToken`'s on-disk
///   spelling. Unlike capitalizing the token directly, `k_ground_mine` reads as two words instead
///   of leaking its token's underscore ("Ground_mine").
[[nodiscard]] constexpr std::string_view grenadeChassisDisplayName(GrenadeChassis chassis) {
    switch (chassis) {
        case GrenadeChassis::k_impact:
            return "Impact";
        case GrenadeChassis::k_bouncy:
            return "Bouncy";
        case GrenadeChassis::k_sticky:
            return "Sticky";
        case GrenadeChassis::k_mine:
            return "Mine";
        case GrenadeChassis::k_ground_mine:
            return "Ground Mine";
    }
    return "Bouncy";
}

/// \brief `payload`'s lowercase config token ("explosive"/"kinetic"/"shock") -- what the
///   `loadouts` config domain's `loadout_N_grenade_payload` field stores on disk.
[[nodiscard]] constexpr std::string_view grenadePayloadToken(GrenadePayload payload) {
    switch (payload) {
        case GrenadePayload::k_explosive:
            return "explosive";
        case GrenadePayload::k_kinetic:
            return "kinetic";
        case GrenadePayload::k_shock:
            return "shock";
    }
    return "explosive";
}

/// \brief The inverse of `grenadePayloadToken`: the `GrenadePayload` whose token equals `token`, or
///   the default (`k_explosive`) for an unrecognized token.
[[nodiscard]] constexpr GrenadePayload grenadePayloadFromToken(std::string_view token) {
    if (token == "kinetic") return GrenadePayload::k_kinetic;
    if (token == "shock") return GrenadePayload::k_shock;
    return GrenadePayload::k_explosive;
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
