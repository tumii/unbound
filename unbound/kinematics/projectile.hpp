/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cassert>
#include <cstdint>

#include "unbound/common/extension.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/shockwave.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/state/projectile.hpp"

// Pure queries over the projectile datum that the sim and presentation both read: its body,
// behaviour and payload, and the out-of-map fade.
namespace unbound {

/// \brief How long a round keeps flying after its centre left the map rectangle before it
///   expires silently.
inline constexpr NanosecondI64 k_out_of_map_fade = std::int64_t{1'000'000'000} * ns;

/// \brief Opacity factor for drawing `p` at `now`: 1 while `p.live.left_map_at` is empty, else
///   `1 - (now - *p.live.left_map_at) / k_out_of_map_fade` clamped to [0, 1]. Pure.
/// \detail An earlier `now` than `*p.live.left_map_at` yields 1 through the clamp.
[[nodiscard]] inline double outOfMapFade(ProjectileState const& p, TickPoint now) {
    if (!p.live.left_map_at.has_value()) return 1.0;
    double const elapsed = static_cast<double>((now - *p.live.left_map_at).numerical_value_in(ns));
    double const fade = static_cast<double>(k_out_of_map_fade.numerical_value_in(ns));
    return std::clamp(1.0 - elapsed / fade, 0.0, 1.0);
}

/// \brief The body `p` flies as: `weapon::projectile(p.spawn.weapon)`.
/// \pre `p.spawn.weapon != weapon::WeaponType::k_none` (every spawn path sets it; the default is
///   `k_ball_launcher`). Violated: asserts in debug, returns `k_none` in release.
[[nodiscard]] constexpr weapon::ProjectileType projectileBody(ProjectileState const& p) {
    assert(p.spawn.weapon != weapon::WeaponType::k_none);
    return weapon::projectile(p.spawn.weapon);
}

/// \brief How `p` reacts to contact: `weapon::behavior(p.spawn.weapon)`.
/// \pre as `projectileBody` (violated: asserts in debug, returns `k_none` in release).
[[nodiscard]] constexpr weapon::ImpactBehavior projectileBehavior(ProjectileState const& p) {
    assert(p.spawn.weapon != weapon::WeaponType::k_none);
    return weapon::behavior(p.spawn.weapon);
}

/// \brief Whether `p` is a hover mine round that has settled: its behaviour (`projectileBehavior`)
///   is `weapon::ImpactBehavior::k_hover` and its motion is `ProjectileMotion::k_hover`. stepWorld
///   converts such a round into a mine deployable on the tick it settles; a client reconstructing
///   remote rounds reads the same rule. A hover-behaviour round in flight, and a non-hover round in
///   any motion, give false.
/// \pre as `projectileBody` (violated: asserts in debug, returns false in release).
[[nodiscard]] constexpr bool settledHoverMine(ProjectileState const& p) {
    return projectileBehavior(p) == weapon::ImpactBehavior::k_hover &&
           p.live.motion == ProjectileMotion::k_hover;
}

/// \brief What `p`'s hit does: `weapon::payload(p.spawn.weapon)`.
/// \pre as `projectileBody` (violated: asserts in debug, returns `k_none` in release).
[[nodiscard]] constexpr weapon::PayloadType projectilePayload(ProjectileState const& p) {
    assert(p.spawn.weapon != weapon::WeaponType::k_none);
    return weapon::payload(p.spawn.weapon);
}

/// \brief The nominal distance a shockwave part `p` has flown at `now`:
///   `min(range, launchSpeedMmPerSecond(weapon) * (now - spawn_timestamp))` with `range` its
///   weapon's `weapon::Shockwave` row's, whatever its bounces or its inherited shooter velocity;
///   0 for a round without a `Shockwave` row. Pure.
/// \pre `now >= p.spawn.spawn_timestamp` (an earlier `now` yields 0).
[[nodiscard]] inline MilliMeterF64 shockwaveDistance(ProjectileState const& p, TickPoint now) {
    weapon::Shockwave const* const wave = extension<weapon::Shockwave>(p.spawn.weapon);
    if (wave == nullptr) return 0.0 * mm;
    double const age_s =
        static_cast<double>((now - p.spawn.spawn_timestamp).numerical_value_in(ns)) / 1e9;
    double const flown = std::max(0.0, launchSpeedMmPerSecond(p.spawn.weapon) * age_s);
    return std::min(flown, wave->range.numerical_value_in(mm)) * mm;
}

/// \brief How much of a shockwave part `p`'s push is left at `now`: `1 - shockwaveDistance(p, now)
///   / range`, in [0, 1], 1 at the muzzle and 0 at the range; 1 for a round without a
///   `weapon::Shockwave` row. What the part's drawn opacity follows. Pure.
/// \pre as `shockwaveDistance`.
[[nodiscard]] inline double shockwaveFade(ProjectileState const& p, TickPoint now) {
    weapon::Shockwave const* const wave = extension<weapon::Shockwave>(p.spawn.weapon);
    if (wave == nullptr) return 1.0;
    double const fraction =
        shockwaveDistance(p, now).numerical_value_in(mm) / wave->range.numerical_value_in(mm);
    return std::clamp(1.0 - fraction, 0.0, 1.0);
}

/// \brief The contact radius of `p` against agents and flags at `now`: for a round with a
///   `weapon::Shockwave` row (a `k_shockwave` body) `start_radius + (end_radius - start_radius) *
///   shockwaveDistance(p, now) / range`, for every other body its row's constant `radius`.
///   Non-decreasing in `now`. Pure.
/// \pre as `shockwaveDistance`.
[[nodiscard]] inline MilliMeterF64 projectileRadius(ProjectileState const& p, TickPoint now) {
    weapon::Shockwave const* const wave = extension<weapon::Shockwave>(p.spawn.weapon);
    if (wave == nullptr) return weapon::describe(weapon::projectile(p.spawn.weapon)).radius;
    double const fraction =
        shockwaveDistance(p, now).numerical_value_in(mm) / wave->range.numerical_value_in(mm);
    return wave->start_radius + ((wave->end_radius - wave->start_radius) * fraction);
}

/// \brief The push one shockwave part `p` gives a target it reaches at `now`: `peak_impulse /
///   pellets * (1 - shockwaveDistance(p, now) / range)` of its weapon's `weapon::Shockwave` row
///   (so the whole shot's parts at the muzzle sum to `peak_impulse`); 0 for any other round.
///   Non-increasing in `now`, 0 at and after the range. Pure.
/// \pre as `shockwaveDistance`.
[[nodiscard]] inline MomentumF64 shockwavePush(ProjectileState const& p, TickPoint now) {
    weapon::Shockwave const* const wave = extension<weapon::Shockwave>(p.spawn.weapon);
    if (wave == nullptr) return 0.0 * kg * mm / s;
    double const pellets = static_cast<double>(weapon::describe(p.spawn.weapon).firing.pellets);
    double const fraction =
        shockwaveDistance(p, now).numerical_value_in(mm) / wave->range.numerical_value_in(mm);
    return wave->peak_impulse / pellets * std::max(0.0, 1.0 - fraction);
}

}  // namespace unbound
