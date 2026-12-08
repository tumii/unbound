/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <span>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/structure/structure_primitive.hpp"

// The flight of a placed deployable that starts in the air, and its landing damage.
namespace unbound {

/// \brief Armor hitpoints per kg of a deployable, as every suit row's armor / mass: a deployable's
///   mass is its hitpoints_max over this, so a landing costs it the same share of its hitpoints a
///   suit's landing at the same closing speed costs the suit.
inline constexpr double k_deployable_hitpoints_per_kg = 5.0;

/// \brief Air drag coefficient of a falling deployable: the grenade body's, which is also the
///   medium suit's (engineering; terminal speed sqrt(k_gravity / this), about 99 m/s).
inline constexpr PerMilliMeterF64 k_deployable_air_drag = weapon::k_grenade_air_drag;

/// \brief Longest straight piece a fall step moves before it tests the map again (engineering:
///   the placement cast's k_deploy_probe_step_mm).
inline constexpr double k_deployable_fall_substep_mm = 50.0;

/// \brief The mass of `d` for its contact damage: `d.spawn.hitpoints_max /
///   k_deployable_hitpoints_per_kg` kg.
/// \pre `d.spawn.hitpoints_max >= 1` (a DeployableState invariant). Pure.
[[nodiscard]] KilogramF64 deployableMass(DeployableState const& d);

/// \brief One fall step's result: the deployable and the hitpoints its contacts removed.
struct DeployableFallTick {
    DeployableState next;
    std::int32_t contact_hitpoints = 0;  ///< hitpoints removed this tick, >= 0
};

/// \brief One tick of flight for a falling deployable: gravity, air drag, walls, ceilings, and
///   the landing on the floor below, with the contact damage of every surface it meets.
/// \pre `dt > 0`; `map` passes validateLayerOrder; `other_solids` holds the boxes of the other
///   live deployables (never `d`'s own).
/// \detail A deployable with `!d.live.falling` is returned unchanged, 0 removed. Otherwise, with
///   centre c, bottom b = c.z - half_extents.z and velocity v (mm/s):
///   1. v1 = v + (-k_gravity on z + airDragAccel(k_deployable_air_drag, v)) * dt; the move is
///      v1 * dt, cut into n = max(1, ceil(|move| / k_deployable_fall_substep_mm)) equal parts d,
///      applied in order.
///   2. Per part, horizontal: when (c.x + d.x, c.y + d.y, c.z) is blocked, x alone is tried from
///      c and then y alone from where the x try left c; an axis that stays blocked is a wall
///      contact at closing speed |v1 on that axis| (once per axis per tick), that component of v1
///      becomes 0 and no later part moves along it.
///   3. Per part, floor: f = the highest of floorUnder(map, c.x, c.y, b) and the top of every map
///      structure or `other_solids` box whose column span at (c.x, c.y) lies wholly at or below
///      b. When f exists and b + d.z <= f, it lands: c.z = f + half_extents.z, a landing contact
///      at closing speed max(0, -v1.z), `falling` false, `fall_velocity` zero, no later part.
///      With no f at all it stops where it is (this part does not move in z): `falling` false,
///      velocity zero, no contact, no later part.
///   4. Per part, otherwise: when d.z > 0 and (c.x, c.y, c.z + half_extents.z + d.z) is blocked, a
///      ceiling contact at closing speed v1.z, v1.z becomes 0 and no later part moves in z; else
///      c.z += d.z.
///   Blocked: pointInSolidColumn, or inside a map structure or an `other_solids` box
///   (structureContainsPoint). The centre is rounded to whole mm per axis (llround), except that
///   a rounded centre that is blocked (a stop just short of a surface-inclusive face) is replaced
///   by the first unblocked of the eight whole-mm floor/ceil corners around the unrounded centre
///   (x outermost, z innermost, floor before ceil), so a stop at a wall never leaves the centre on
///   the face; when all eight are blocked too (a centre that starts inside solid), the per-axis
///   llround is kept. While still falling,
///   `fall_velocity` is v1 (with the zeroed axes) rounded per axis to whole mm/s (llround).
///   Damage: demand = the sum over this tick's contacts of contactHitpoints(deployableMass(d),
///   0, closing speed); removed = min(hitpoints, contactArmorHitpoints(demand)) comes off
///   `hitpoints` directly (the shield is untouched); `last_damage = now` when removed > 0. So a
///   contact at or below k_contact_safe_speed costs nothing, and at a given closing speed every
///   kind loses the same share of hitpoints_max (up to rounding). Every field not named here is
///   copied. Emits nothing. Pure.
/// \todo ISSUE 26-11-28-13 A fallen deployable can rest half inside a wall or fall past a ledge
/// \todo ISSUE 26-11-28-14 Deployable fall: horizontal blocked-move rule to confirm
[[nodiscard]] DeployableFallTick stepDeployableFall(
    DeployableState const& d, GameMap const& map, std::span<StructurePrimitive const> other_solids,
    TickPoint now, NanosecondI64 dt);

}  // namespace unbound
