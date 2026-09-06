#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/weapon_table.hpp"

// The tutorial course's one table of every course coordinate (PLAN-tutorial-map,
// PLAN-improve-first-half-of-tutorial): terrain profile knots, structure placements and
// deployable placements described in the plan's design section are baked into
// maps/tutorial_source/gen_tutorial.py; this header is the same numbers read back by the
// sim/director side, pinned against the baked map by world/tutorial_map_test.cc. Data leaf:
// depends on physics:types only (WeaponType, Loadout, DeployableState), so world's map test can
// depend on it without world depending on physics:sim.
namespace unbound::tutorial {

/// \brief The course's phases, in play order. The checklist shows one task per phase.
enum class Phase : std::uint8_t {
    k_name,
    k_move,
    k_jump,
    k_step,
    k_ski,
    k_bowl_exit,
    k_building,
    k_gap,
    k_fire,
    k_blocks,
    k_shielded,
    k_switch,
    k_lessons,
    k_boss,
    k_view_3d,
    k_view_third,
    k_view_first,
    k_done,
};

/// \brief Number of `Phase` values.
inline constexpr std::size_t k_phase_count = 18;

inline constexpr double k_boss_x_mm = 172000.0;
inline constexpr double k_boss_z_mm = 14000.0;
inline constexpr double k_arena_entry_x_mm = 110000.0;
inline constexpr double k_far_shore_x_mm = 46000.0;
inline constexpr double k_tunnel_wall_x_min_mm = 66000.0;
inline constexpr double k_roof_x_min_mm = -50000.0;
inline constexpr double k_roof_x_max_mm = -30000.0;
inline constexpr double k_valley_x_min_mm = 16000.0;
inline constexpr double k_valley_x_max_mm = 50000.0;
inline constexpr double k_slope_x_mm = -150000.0;
inline constexpr double k_bowl_exit_x_mm = -70000.0;
inline constexpr double k_move_left_x_mm = -195000.0;
inline constexpr double k_move_right_x_mm = -185000.0;
inline constexpr std::array<double, 3> k_block_x_mm = {74000.0, 78000.0, 82000.0};
inline constexpr std::array<double, 2> k_shielded_block_x_mm = {92000.0, 96000.0};
inline constexpr std::int32_t k_shielded_block_hitpoints = 60;
inline constexpr std::int32_t k_shielded_damage_to_advance = 100;
inline constexpr std::int32_t k_ski_ticks_to_advance = 100;
inline constexpr std::int32_t k_valley_stuck_ticks = 100;

/// The server-assigned id the director spawns the scripted heavy on -- above any bot id
/// spawnBots mints (1..N).
inline constexpr std::uint64_t k_boss_agent_id = 100;
/// \brief The server-assigned id the tutor speaks as -- above the boss (100) and any bot id.
inline constexpr std::uint64_t k_tutor_agent_id = 101;

/// \brief Where the ego (re)spawns while `phase` is active (x, mm): the start of the phase's
///   section. k_name..k_step: -190000; k_ski, k_bowl_exit: -150000; k_building: -70000; k_gap:
///   -40000; k_fire..k_lessons: 58000; k_boss..k_done: 106000. y is always 0. Pure.
[[nodiscard]] constexpr double sectionSpawnXmm(Phase phase) {
    switch (phase) {
        case Phase::k_name:
        case Phase::k_move:
        case Phase::k_jump:
        case Phase::k_step:
            return -190000.0;
        case Phase::k_ski:
        case Phase::k_bowl_exit:
            return -150000.0;
        case Phase::k_building:
            return -70000.0;
        case Phase::k_gap:
            return -40000.0;
        case Phase::k_fire:
        case Phase::k_blocks:
        case Phase::k_shielded:
        case Phase::k_switch:
        case Phase::k_lessons:
            return 58000.0;
        case Phase::k_boss:
        case Phase::k_view_3d:
        case Phase::k_view_third:
        case Phase::k_view_first:
        case Phase::k_done:
            return 106000.0;
    }
    return -190000.0;
}

/// \brief The surface height (z, mm) the ego stands on at sectionSpawnXmm(phase): the walkable
///   surface there, NOT the highest one (the arena and corridor sit under roofs, so
///   spawnSurfaceHeight would resolve to the roof top). k_name..k_bowl_exit: 20000 (plateau);
///   k_building: 18000; k_gap: 24000 (building roof); k_fire..k_done: 14000 (shore_platform top).
///   Pure.
[[nodiscard]] constexpr double sectionSpawnZmm(Phase phase) {
    switch (phase) {
        case Phase::k_name:
        case Phase::k_move:
        case Phase::k_jump:
        case Phase::k_step:
        case Phase::k_ski:
        case Phase::k_bowl_exit:
            return 20000.0;
        case Phase::k_building:
            return 18000.0;
        case Phase::k_gap:
            return 24000.0;
        case Phase::k_fire:
        case Phase::k_blocks:
        case Phase::k_shielded:
        case Phase::k_switch:
        case Phase::k_lessons:
        case Phase::k_boss:
        case Phase::k_view_3d:
        case Phase::k_view_third:
        case Phase::k_view_first:
        case Phase::k_done:
            return 14000.0;
    }
    return 20000.0;
}

/// \brief The ego's inventory while `phase` is active (light suit throughout the course).
/// \detail k_name..k_gap: {melee, none, none, none, none}; k_fire..k_shielded: {melee,
///   ball_launcher, none, none, none} (the ball launcher is sidearm-sized -- SlotCategory
///   sidearm, the sidearm slot); k_switch..k_done: {melee, pistol, chaingun_s, none, none} -- the
///   ball launcher is REPLACED by the pistol once the player reaches the weapon-switch phase
///   (developer correction 2026-09-05: melee is never taught as a course mechanic -- it stays in
///   the loadout only because physics/loadout.hpp's validateLoadout never allows an empty melee
///   slot -- and no phase ever teaches or shows it). Every one satisfies validateLoadout for
///   SuitType::k_light: a light suit has only the melee, sidearm and small slots
///   (physics/loadout.hpp's suitHasSlot), so a sidearm-category weapon (ball launcher, pistol)
///   and a small-category one (chaingun_s) are the two non-melee slots it can ever fill; it can
///   never also hold a medium-category weapon (e.g. a disc launcher M) alongside either. Pure.
[[nodiscard]] constexpr std::array<WeaponType, k_inventory_slot_count> weaponsForPhase(
    Phase phase) {
    switch (phase) {
        case Phase::k_name:
        case Phase::k_move:
        case Phase::k_jump:
        case Phase::k_step:
        case Phase::k_ski:
        case Phase::k_bowl_exit:
        case Phase::k_building:
        case Phase::k_gap:
            return {WeaponType::k_melee, WeaponType::k_none, WeaponType::k_none, WeaponType::k_none,
                    WeaponType::k_none};
        case Phase::k_fire:
        case Phase::k_blocks:
        case Phase::k_shielded:
            return {WeaponType::k_melee, WeaponType::k_ball_launcher, WeaponType::k_none,
                    WeaponType::k_none, WeaponType::k_none};
        case Phase::k_switch:
        case Phase::k_lessons:
        case Phase::k_boss:
        case Phase::k_view_3d:
        case Phase::k_view_third:
        case Phase::k_view_first:
        case Phase::k_done:
            return {WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_chaingun_s,
                    WeaponType::k_none, WeaponType::k_none};
    }
    return {WeaponType::k_melee, WeaponType::k_none, WeaponType::k_none, WeaponType::k_none,
            WeaponType::k_none};
}

/// \brief The equipped slot a grant or spawn selects for `phase`: 1 (sidearm) from k_fire on,
///   0 (melee) before.
[[nodiscard]] constexpr std::uint8_t spawnSlotForPhase(Phase phase) {
    switch (phase) {
        case Phase::k_name:
        case Phase::k_move:
        case Phase::k_jump:
        case Phase::k_step:
        case Phase::k_ski:
        case Phase::k_bowl_exit:
        case Phase::k_building:
        case Phase::k_gap:
            return 0;
        default:
            return 1;
    }
}

/// \brief Whether `phase` should let melee show in the weapons widget.
/// \detail False for every 2D phase (k_name..k_boss): melee is never taught as a course mechanic
///   there (developer correction 2026-09-05) even though `weaponsForPhase` always carries it in
///   slot 0 (validateLoadout never allows an empty melee slot). True from k_view_3d on, where the
///   course hands off to 3D. Pure.
[[nodiscard]] constexpr bool meleeVisibleForPhase(Phase phase) {
    return static_cast<std::uint8_t>(phase) >= static_cast<std::uint8_t>(Phase::k_view_3d);
}

/// \brief Whether `phase` should let the arm (grenade) row show in the weapons widget.
/// \detail False for EVERY phase (developer 2026-09-06): no phase in this course ever grants a
///   throwable -- `weaponsForPhase` never touches `PlayerState::arm_item`/`grenade`, which default
///   to a live grenade regardless of phase, so the shell must gate the row itself rather than key
///   off the loadout. Mirrors `meleeVisibleForPhase`'s shape so a future phase that does grant one
///   only has to change this switch. Pure.
[[nodiscard]] constexpr bool armVisibleForPhase(Phase phase) {
    (void)phase;
    return false;
}

/// \brief Whether the energy bar should show while `phase` is active: true from k_building on
///   (the first phase that unlocks the jet). Pure.
[[nodiscard]] constexpr bool energyBarVisibleForPhase(Phase phase) {
    return static_cast<std::uint8_t>(phase) >= static_cast<std::uint8_t>(Phase::k_building);
}

/// \brief Whether the health and shield bars should show while `phase` is active: true from
///   k_fire on (the first phase with a weapon in hand). Pure.
[[nodiscard]] constexpr bool healthBarsVisibleForPhase(Phase phase) {
    return static_cast<std::uint8_t>(phase) >= static_cast<std::uint8_t>(Phase::k_fire);
}

/// \brief The boss's loadout: heavy, {melee, shotgun, grenade_launcher_s, disc_launcher_m,
///   mortar} (the draft's "mortar, medium disc, light grenade, shotgun"). Satisfies
///   validateLoadout.
[[nodiscard]] constexpr Loadout bossLoadout() {
    return Loadout{SuitType::k_heavy,
                   {WeaponType::k_melee, WeaponType::k_shotgun, WeaponType::k_grenade_launcher_s,
                    WeaponType::k_disc_launcher_m, WeaponType::k_mortar}};
}

/// \brief The five blocks in placement order (the plan's course table), as DeployableState
///   values with `id == 0` (GameServer::addDeployable mints the ids).
/// \detail Every one has `half_extents (1000, 40000, 1000)` mm, `center.z 15000` mm, yaw 0,
///   team 0, owner 0. Blocks 1-3 (x 74000, 78000, 82000 mm) have hitpoints 1/1 and no shield;
///   shielded 1-2 (x 92000, 96000 mm) have hitpoints 60/60 and shield 500/500.
[[nodiscard]] std::array<DeployableState, 5> courseDeployables();

}  // namespace unbound::tutorial
