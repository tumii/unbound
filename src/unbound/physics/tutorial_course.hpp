#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/weapon_table.hpp"

// The tutorial course's one table of every course coordinate (PLAN-tutorial-map,
// PLAN-improve-first-half-of-tutorial, PLAN-tutorial-playtest-findings): terrain profile knots,
// structure placements and deployable placements described in the plan's design section are
// baked into maps/tutorial_source/gen_tutorial.py; this header is the same numbers read back by
// the sim/director side, pinned against the baked map by world/tutorial_map_test.cc. Data leaf:
// depends on physics:types only (WeaponType, Loadout, DeployableState), so world's map test can
// depend on it without world depending on physics:sim.
namespace unbound::tutorial {

/// \brief The course's phases, in play order. The checklist shows one task per phase.
/// \detail k_room/k_disc/k_grenades are new (PLAN-tutorial-playtest-findings finding 4): the
///   ball-launcher blocks and the shielded blocks now flank an interior room, entered at
///   phaseAdvanceXMm(k_room); k_shielded is repurposed to teach the pistol (granted on room entry)
///   by a single landed hit rather than a cumulative damage threshold; k_disc teaches the disc
///   launcher S (granted once that hit lands) by destroying the first shielded block; k_grenades
///   teaches the arm's bouncy explosive grenades (armVisibleForPhase turns true here) by destroying
///   the second. k_switch is gone -- there is no chaingun in this course any more. k_keys
///   (PLAN-tutorial-key-setup) is the key walkthrough, between k_view_first and k_done: the last
///   task before the course hands the player their own config.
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
    k_room,
    k_shielded,
    k_disc,
    k_grenades,
    k_lessons,
    k_boss,
    k_view_3d,
    k_view_third,
    k_view_first,
    k_keys,
    k_done,
};

/// \brief Number of `Phase` values.
inline constexpr std::size_t k_phase_count = 21;

/// \brief The last enemy's roster name (finding 5): the one string constant the director passes
///   to wherever the boss's `PlayerTag` is built (today `app/session.cpp`'s `publish_local_tag`,
///   which already names `k_tutor_agent_id`'s tag the same way) -- so both agree without a second
///   copy of the text.
inline constexpr std::string_view k_boss_name = "BOSS_2D";

inline constexpr double k_boss_x_mm = 244000.0;
inline constexpr double k_boss_z_mm = 7000.0;
inline constexpr double k_valley_x_min_mm = 18000.0;
inline constexpr double k_valley_x_max_mm = 66000.0;
inline constexpr double k_move_left_x_mm = -195000.0;
inline constexpr double k_move_right_x_mm = -185000.0;
inline constexpr std::array<double, 3> k_block_x_mm = {82000.0, 86000.0, 90000.0};
inline constexpr std::array<double, 2> k_shielded_block_x_mm = {98000.0, 120000.0};
inline constexpr std::int32_t k_shielded_block_hitpoints = 60;
inline constexpr std::int32_t k_ski_ticks_to_advance = 100;
inline constexpr std::int32_t k_valley_stuck_ticks = 100;

/// The server-assigned id the director spawns the scripted heavy on -- above any bot id
/// spawnBots mints (1..N).
inline constexpr std::uint64_t k_boss_agent_id = 100;
/// \brief The server-assigned id the tutor speaks as -- above the boss (100) and any bot id.
inline constexpr std::uint64_t k_tutor_agent_id = 101;

/// \brief Where the ego (re)spawns while `phase` is active (x, mm): the start of the phase's
///   section. k_name..k_step: -190000; k_ski, k_bowl_exit: -150000; k_building: -70000; k_gap:
///   -40000; k_fire..k_lessons: 70000 (4 m past the shore plate's west edge); k_boss..k_keys..
///   k_done: 174000 (6 m inside the arena). y is always 0. Pure.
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
        case Phase::k_room:
        case Phase::k_shielded:
        case Phase::k_disc:
        case Phase::k_grenades:
        case Phase::k_lessons:
            return 70000.0;
        case Phase::k_boss:
        case Phase::k_view_3d:
        case Phase::k_view_third:
        case Phase::k_view_first:
        case Phase::k_keys:
        case Phase::k_done:
            return 174000.0;
    }
    return -190000.0;
}

/// \brief The x (mm) the ego must reach for `phase` to complete, or nullopt when `phase` has a
///   completion rule of its own (a key press, a world event, a counter).
/// \detail The course's position triggers are FULL SLICES: bounded only in x, open in y and z, so
///   a phase can never be missed by passing over or beside its landmark -- the house roof used to
///   demand a landing (`grounded` inside the house's own footprint), which a jetting player flies
///   straight past. Values, in phase order: k_step -150000 (the slope's foot), k_bowl_exit -70000
///   (the bowl's east lip), k_building -40000 (the house's mid-plane: the house is solid from
///   14.5 m to its 24 m roof over x -50000..-30000, so the roof is the only way through that x),
///   k_gap 68000 (2 m past the shore plate's west edge at 66000, so the task ticks just after the
///   landing rather than in mid-air over it), k_room 94000, k_lessons 178000. Every parcours
///   phase (k_p_leave..k_p_exit) returns nullopt -- they complete on a checkpoint instead (see
///   checkpointForPhase). Every other phase returns nullopt. Pure.
[[nodiscard]] constexpr std::optional<double> phaseAdvanceXMm(Phase phase) {
    switch (phase) {
        case Phase::k_step:
            return -150000.0;
        case Phase::k_bowl_exit:
            return -70000.0;
        case Phase::k_building:
            return -40000.0;
        case Phase::k_gap:
            return 68000.0;
        case Phase::k_room:
            return 94000.0;
        case Phase::k_lessons:
            return 178000.0;
        default:
            return std::nullopt;
    }
}

/// \brief The earliest phase sharing `phase`'s own `sectionSpawnXmm` -- the "zone" a section-spawn
///   group forms (PLAN-tutorial-playtest-findings finding 2): the checklist shows only the tasks
///   from `zoneStartPhase(active)` to the active phase. Pure.
/// \pre `phase` is a valid `Phase` (`static_cast<std::uint8_t>(phase) < k_phase_count`).
[[nodiscard]] constexpr Phase zoneStartPhase(Phase phase) {
    auto idx = static_cast<std::uint8_t>(phase);
    double const x = sectionSpawnXmm(phase);
    while (idx > 0 && sectionSpawnXmm(static_cast<Phase>(idx - 1)) == x) --idx;
    return static_cast<Phase>(idx);
}

/// \brief The latest phase sharing `phase`'s own `sectionSpawnXmm` -- the last task of the zone
///   `phase` belongs to. Pure.
/// \pre `phase` is a valid `Phase` (`static_cast<std::uint8_t>(phase) < k_phase_count`).
[[nodiscard]] constexpr Phase zoneEndPhase(Phase phase) {
    auto idx = static_cast<std::uint8_t>(phase);
    double const x = sectionSpawnXmm(phase);
    while (idx + 1 < k_phase_count && sectionSpawnXmm(static_cast<Phase>(idx + 1)) == x) ++idx;
    return static_cast<Phase>(idx);
}

/// \brief The surface height (z, mm) the ego stands on at sectionSpawnXmm(phase): the walkable
///   surface there, NOT the highest one (the arena and corridor sit under roofs, so
///   spawnSurfaceHeight would resolve to the roof top). k_name..k_bowl_exit: 20000 (plateau);
///   k_building: 18000; k_gap: 24000 (building roof); k_fire..k_keys..k_done: 7000 (shore_plate
///   top). Pure.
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
        case Phase::k_room:
        case Phase::k_shielded:
        case Phase::k_disc:
        case Phase::k_grenades:
        case Phase::k_lessons:
        case Phase::k_boss:
        case Phase::k_view_3d:
        case Phase::k_view_third:
        case Phase::k_view_first:
        case Phase::k_keys:
        case Phase::k_done:
            return 7000.0;
    }
    return 20000.0;
}

/// \brief The ego's inventory while `phase` is active (light suit throughout the course).
/// \detail k_name..k_room: {melee, none/ball_launcher, none, none, none} -- k_fire..k_room carry
///   the ball launcher (sidearm slot), granted on k_fire's own entry; k_shielded..k_boss..k_done
///   carry the pistol (sidearm), granted on k_shielded's entry the tick after the ego crosses
///   phaseAdvanceXMm(k_room); k_disc on carries the pistol AND the disc launcher S (small slot),
///   granted on k_disc's entry once the first shielded block took a hit -- neither is ever
///   replaced again, so k_disc..k_done share one weapon set. Melee is never taught as a course
///   mechanic (developer correction 2026-09-05) even though it always fills slot 0
///   (validateLoadout never allows an empty melee slot), and no phase in this course grants a
///   chaingun (developer correction 2026-09-06, finding 4: "pistol and disc launcher S, not
///   chaingun"). Every one satisfies validateLoadout for SuitType::k_light: a light suit has only
///   the melee, sidearm and small slots (physics/loadout.hpp's suitHasSlot), so a sidearm-category
///   weapon (ball launcher, pistol) and a small-category one (disc launcher S) are the two
///   non-melee slots it can ever fill; it can never also hold a medium-category weapon alongside
///   either. Pure.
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
            return {WeaponType::k_melee, WeaponType::k_none, WeaponType::k_none,
                    WeaponType::k_none,  WeaponType::k_none, WeaponType::k_none};
        case Phase::k_fire:
        case Phase::k_blocks:
        case Phase::k_room:
            return {WeaponType::k_melee, WeaponType::k_ball_launcher, WeaponType::k_none,
                    WeaponType::k_none,  WeaponType::k_none,          WeaponType::k_none};
        case Phase::k_shielded:
            return {WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_none,
                    WeaponType::k_none,  WeaponType::k_none,   WeaponType::k_none};
        case Phase::k_disc:
        case Phase::k_grenades:
        case Phase::k_lessons:
        case Phase::k_boss:
        case Phase::k_view_3d:
        case Phase::k_view_third:
        case Phase::k_view_first:
        case Phase::k_keys:
        case Phase::k_done:
            return {WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_disc_launcher_s,
                    WeaponType::k_none,  WeaponType::k_none,   WeaponType::k_none};
    }
    return {WeaponType::k_melee, WeaponType::k_none, WeaponType::k_none,
            WeaponType::k_none,  WeaponType::k_none, WeaponType::k_none};
}

/// \brief The equipped slot a grant or spawn selects for `phase`: 0 (melee) before k_fire, 1
///   (sidearm) from k_fire through k_shielded and again from k_grenades on, 2 (small) for k_disc
///   itself (so the newly-granted disc launcher is what fires first).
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
        case Phase::k_disc:
            return 2;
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
/// \detail False before k_grenades, true from k_grenades on (PLAN-tutorial-playtest-findings
///   finding 4): k_grenades is the phase that teaches the arm's bouncy explosive grenades (the
///   default GrenadeSpec, {k_bouncy, k_explosive}) and their regen rule, so this is the first
///   phase the shell's weapons widget should show the row -- before it, `PlayerState::arm_item`/
///   `grenade` still default to a live grenade regardless of phase, but no phase names it as a
///   course mechanic yet. Pure.
[[nodiscard]] constexpr bool armVisibleForPhase(Phase phase) {
    return static_cast<std::uint8_t>(phase) >= static_cast<std::uint8_t>(Phase::k_grenades);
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
///   mortar} (the draft's "mortar, medium disc, light grenade, shotgun"), arm grenade
///   {k_sticky, k_kinetic} (PLAN-tutorial-playtest-findings finding 6: the behind-the-player
///   branch alternates sticky kinetic grenades with the shotgun). Satisfies validateLoadout.
[[nodiscard]] constexpr Loadout bossLoadout() {
    return Loadout{SuitType::k_heavy,
                   {WeaponType::k_melee, WeaponType::k_shotgun, WeaponType::k_grenade_launcher_s,
                    WeaponType::k_disc_launcher_m, WeaponType::k_mortar, WeaponType::k_none},
                   GrenadeSpec{GrenadeChassis::k_sticky, GrenadePayload::k_kinetic}};
}

/// \brief The five blocks in placement order (the plan's course table), as DeployableState
///   values with `id == 0` (GameServer::addDeployable mints the ids).
/// \detail Every one has `half_extents (1000, 40000, 1000)` mm, `center.z 8000` mm (0.2 m under
///   room1_ceiling's own bottom face), yaw 0, team 0, owner 0. Blocks 1-3 (x 82000, 86000, 90000
///   mm) have hitpoints 1/1 and no shield; shielded 1-2 (x 98000, 120000 mm) have hitpoints 60/60
///   and shield 500/500.
[[nodiscard]] std::array<DeployableState, 5> courseDeployables();

}  // namespace unbound::tutorial
