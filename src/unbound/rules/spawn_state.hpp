#pragma once

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {

/// \brief Flying-start spawn height (mm) above whatever the ground is at the chosen point,
///   both at startup and on every respawn -- makeSpawnState/makeSpawnStateOnSurface's own
///   fixed offset.
/// \detail Exported so a caller that must reproduce a spawn's z outside this header (e.g. a
///   test) reads the one authoritative number instead of a second copy of it.
inline constexpr double k_spawn_height_above_ground_mm = 10000.0;

/// \brief Builds a fresh spawn `PlayerState` for `loadout` at (`spawn_x`, `spawn_y`) mm: feet
///   `k_spawn_height_above_ground_mm` above the highest surface, full energy/armor,
///   `spawn_hold_remaining_ns = spawn_hold`.
/// \detail Ground height is resolved from `map`, the body starts `k_spawn_height_above_ground_mm`
///   above it (a flying start), energy/armor start full for `loadout.suit`, and `loadout`'s own
///   suit/weapons are copied in verbatim. `current_slot` is set by unbound/game/loadout.hpp's
///   `defaultSpawnSlot(loadout.weapons)` -- the occupied non-melee slot holding the
///   LARGEST-category weapon (sidearm < small < medium < large; ties go to the higher slot index),
///   so a fresh spawn always draws its biggest gun regardless of which slot it sits in -- and every
///   slot's cooldown starts at zero. `magazine_rounds[i]` is stamped to
///   `magazineRounds(loadout.weapons[i])` (0 for a non-magazine weapon) and
///   `magazine_reload_remaining` starts all-zero. Also sets `arm_weapon = armWeapon(loadout)` (the
///   arm slot, or `weapon::k_default_arm_throw` for an empty one) and `arm_item =
///   armItemForWeapon(arm_weapon)`; `weapons[k_arm]` stays occupied only while that item is
///   `k_weapon` (emptied otherwise). Sets `arm.items_ready` to `armCapacity(loadout.suit,
///   arm_item)` (a full pouch), and zeros
///   `arm.refill_remaining_ns`. Every respawn into a world that can still hold the agent's placed
///   items goes through GameServer::resetAgent, which trims the pouch by the owner's live placed
///   mines or marker turrets; the other paths (the offline local respawn, `makeWorld`, bots)
///   start in worlds where the agent owns nothing, so the full pouch stands. Used by the local
///   respawn flow (main thread), the session threads' world composition, and the host's server-side
///   spawn factory. Delegates to `makeSpawnStateOnSurface` below, so it carries the same guarantee:
///   `last_damage` and `last_shield_block` (state/agent.hpp) start unset on every fresh spawn,
///   never inherited from a previous life.
/// \pre `spawn_hold >= 0 ns`; a negative value is a programming error (assert). `loadout.suit` is
///   a valid suit (`< suit::SuitType::k_count`, see suit::describe).
/// \todo ISSUE 26-08-04-12 Local-play respawn path: spawn rules, bot pouches, rebuild timing
PlayerState makeSpawnState(GameMap const& map, double spawn_x, double spawn_y,
                           Loadout const& loadout, NanosecondI64 spawn_hold);

/// \brief A fresh spawn body standing on an explicit surface: position (spawn_x, spawn_y,
///   surface_z + k_spawn_height_above_ground_mm), full energy/armor, `loadout`'s weapons with
///   defaultSpawnSlot, cooldowns 0, magazines stamped full per weapon, grenades per suit,
///   `spawn_hold`. No map lookup.
/// \detail `makeSpawnState(map, x, y, loadout, hold)` delegates to this with `surface_z =
///   spawnSurfaceHeight(map, x, y)` -- callers that already know the exact walkable surface pass
///   it directly instead. Builds the returned `PlayerState` by default-
///   constructing then filling only the fields this doc names -- so every field it does NOT name,
///   including `last_damage` and `last_shield_block` (state/agent.hpp), starts at its
///   default-constructed `nullopt`: a respawned body never carries a shield-regen gate or a
///   shield-flash timestamp over from whatever its previous life last held.
/// \pre `spawn_hold >= 0 ns` (assert); `loadout.suit` is a valid suit (`<
/// suit::SuitType::k_count`).
/// \todo ISSUE 26-09-02-06 App tidy-up: fold the spawn helper
[[nodiscard]] PlayerState makeSpawnStateOnSurface(double spawn_x, double spawn_y, double surface_z,
                                                  Loadout const& loadout, NanosecondI64 spawn_hold);

}  // namespace unbound
