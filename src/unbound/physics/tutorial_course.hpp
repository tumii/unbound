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
///   (PLAN-tutorial-key-setup) is the key walkthrough, between k_view_first and k_keys' own
///   successor: the last task before the course hands the player their own config. k_p_* are the
///   3D parcours stations (PLAN-tutorial-3d-parcours), reached in order along the half-circle
///   track from the arena back to the player's first spawn: k_p_leave (out of the base,
///   mouselook), k_p_ski (down the first hills), k_p_dash (over the dash wall), k_p_grind (along
///   the grind wall with ski held), k_p_pipe (through the half-pipe), k_p_speed (through the
///   speed gate above k_speed_gate_min_mm_s), k_p_height (up to the beacon) and k_p_exit (the
///   exit zone beside the start spawn, which completes the course).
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
    k_p_leave,
    k_p_ski,
    k_p_dash,
    k_p_grind,
    k_p_pipe,
    k_p_speed,
    k_p_height,
    k_p_exit,
    k_done,
};

/// \brief Number of `Phase` values.
inline constexpr std::size_t k_phase_count = 29;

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

/// \brief A point in the course's world frame, millimetres.
struct CoursePoint {
    double x_mm = 0.0;
    double y_mm = 0.0;
    double z_mm = 0.0;
};

/// \brief Where the ego (re)spawns while `phase` is active: the start of the phase's section.
/// \detail Replaces the old separate sectionSpawnXmm/sectionSpawnZmm (y was always 0 while the
///   course was 2D). 2D sections, unchanged in meaning and shifted to the new layout:
///   k_name..k_step (-190000, 0, 20000); k_ski, k_bowl_exit (-150000, 0, 20000); k_building
///   (-70000, 0, 18000); k_gap (-40000, 0, 24000) -- the house roof; k_fire..k_lessons (70000, 0,
///   7000) -- 4 m past the shore plate's west edge; k_boss..k_keys (174000, 0, 7000) -- 6 m
///   inside the arena. Parcours stations spawn at the PREVIOUS station's checkpoint, on the
///   ground: k_p_leave (250000, 50000, z) -- north of `arena_roof`'s own y extent (+-40000), so
///   `spawnSurfaceHeight` resolves to `arena_plate`'s top and not to the roof --, k_p_ski
///   (246000, 46000, z), k_p_dash (216000, 116000, z), k_p_grind (156000, 180000, z), k_p_pipe
///   (53000, 220000, z), k_p_speed (-59000, 201000, z), k_p_height (-126000, 156000, z), k_p_exit
///   (-180000, 68000, z); for every one of those `z_mm` is 0 and `sectionSpawnUsesMapSurface` is
///   true (see below). `k_p_pipe`/`k_p_speed` are `checkpointForPhase(k_p_grind)`/
///   `checkpointForPhase(k_p_pipe)`'s own centres, moved a few metres along the track off their
///   original placement (see `checkpointForPhase`'s own \detail) -- not the raw previous-station
///   pattern's numbers used elsewhere in this list. `k_done` shares `k_p_exit`'s own point (the
///   same zone, see `zoneIndex`) -- never actually used to spawn the ego (the course is complete
///   by then), kept only so this stays a total function. Pure.
[[nodiscard]] constexpr CoursePoint sectionSpawn(Phase phase) {
    switch (phase) {
        case Phase::k_name:
        case Phase::k_move:
        case Phase::k_jump:
        case Phase::k_step:
            return {-190000.0, 0.0, 20000.0};
        case Phase::k_ski:
        case Phase::k_bowl_exit:
            return {-150000.0, 0.0, 20000.0};
        case Phase::k_building:
            return {-70000.0, 0.0, 18000.0};
        case Phase::k_gap:
            return {-40000.0, 0.0, 24000.0};
        case Phase::k_fire:
        case Phase::k_blocks:
        case Phase::k_room:
        case Phase::k_shielded:
        case Phase::k_disc:
        case Phase::k_grenades:
        case Phase::k_lessons:
            return {70000.0, 0.0, 7000.0};
        case Phase::k_boss:
        case Phase::k_view_3d:
        case Phase::k_view_third:
        case Phase::k_view_first:
        case Phase::k_keys:
            return {174000.0, 0.0, 7000.0};
        case Phase::k_p_leave:
            return {250000.0, 50000.0, 0.0};
        case Phase::k_p_ski:
            return {246000.0, 46000.0, 0.0};
        case Phase::k_p_dash:
            return {216000.0, 116000.0, 0.0};
        case Phase::k_p_grind:
            return {156000.0, 180000.0, 0.0};
        case Phase::k_p_pipe:
            return {53000.0, 220000.0, 0.0};
        case Phase::k_p_speed:
            return {-59000.0, 201000.0, 0.0};
        case Phase::k_p_height:
            return {-126000.0, 156000.0, 0.0};
        case Phase::k_p_exit:
        case Phase::k_done:
            return {-180000.0, 68000.0, 0.0};
    }
    return {-190000.0, 0.0, 20000.0};
}

/// \brief Whether `sectionSpawn(phase)`'s `z_mm` must be ignored and the map's own
///   `spawnSurfaceHeight` used instead.
/// \detail True for every parcours station (k_p_leave..k_p_exit) and `k_done` (which shares
///   k_p_exit's own point): they stand on terrain or a previous obstacle's own top, with nothing
///   above them, so the highest surface IS the walkable one. False for every 2D phase, whose
///   sections sit under a roof `spawnSurfaceHeight` would resolve to instead -- those keep the
///   explicit `z_mm` and go through app/session.hpp's `makeSpawnStateOnSurface`. Pure.
[[nodiscard]] constexpr bool sectionSpawnUsesMapSurface(Phase phase) {
    return static_cast<std::uint8_t>(phase) >= static_cast<std::uint8_t>(Phase::k_p_leave);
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

/// \brief The checklist zone `phase` belongs to: 0 for k_name..k_step, 1 for k_ski/k_bowl_exit,
///   2 for k_building, 3 for k_gap, 4 for k_fire..k_lessons, 5 for k_boss..k_keys, then one zone
///   per parcours station (6..13, k_p_leave..k_p_exit in order), and 13 again for k_done (the
///   same zone as k_p_exit, the course's own last station).
/// \detail Phases in one zone share a `sectionSpawn`. Replaces the old rule of comparing
///   `sectionSpawnXmm` values with `==` -- on the half-circle two stations can share an x
///   without sharing a section. `zoneStartPhase`/`zoneEndPhase` are rewritten on top of this and
///   keep their contracts. Pure.
/// \pre `phase` is a valid `Phase` (`static_cast<std::uint8_t>(phase) < k_phase_count`).
[[nodiscard]] constexpr std::uint8_t zoneIndex(Phase phase) {
    switch (phase) {
        case Phase::k_name:
        case Phase::k_move:
        case Phase::k_jump:
        case Phase::k_step:
            return 0;
        case Phase::k_ski:
        case Phase::k_bowl_exit:
            return 1;
        case Phase::k_building:
            return 2;
        case Phase::k_gap:
            return 3;
        case Phase::k_fire:
        case Phase::k_blocks:
        case Phase::k_room:
        case Phase::k_shielded:
        case Phase::k_disc:
        case Phase::k_grenades:
        case Phase::k_lessons:
            return 4;
        case Phase::k_boss:
        case Phase::k_view_3d:
        case Phase::k_view_third:
        case Phase::k_view_first:
        case Phase::k_keys:
            return 5;
        case Phase::k_p_leave:
            return 6;
        case Phase::k_p_ski:
            return 7;
        case Phase::k_p_dash:
            return 8;
        case Phase::k_p_grind:
            return 9;
        case Phase::k_p_pipe:
            return 10;
        case Phase::k_p_speed:
            return 11;
        case Phase::k_p_height:
            return 12;
        case Phase::k_p_exit:
        case Phase::k_done:
            return 13;
    }
    return 0;
}

/// \brief The earliest phase sharing `phase`'s own `zoneIndex` -- the "zone" a section-spawn
///   group forms (PLAN-tutorial-playtest-findings finding 2): the checklist shows only the tasks
///   from `zoneStartPhase(active)` to the active phase. Pure.
/// \pre `phase` is a valid `Phase` (`static_cast<std::uint8_t>(phase) < k_phase_count`).
[[nodiscard]] constexpr Phase zoneStartPhase(Phase phase) {
    auto idx = static_cast<std::uint8_t>(phase);
    std::uint8_t const zone = zoneIndex(phase);
    while (idx > 0 && zoneIndex(static_cast<Phase>(idx - 1)) == zone) --idx;
    return static_cast<Phase>(idx);
}

/// \brief The latest phase sharing `phase`'s own `zoneIndex` -- the last task of the zone `phase`
///   belongs to. Pure.
/// \pre `phase` is a valid `Phase` (`static_cast<std::uint8_t>(phase) < k_phase_count`).
[[nodiscard]] constexpr Phase zoneEndPhase(Phase phase) {
    auto idx = static_cast<std::uint8_t>(phase);
    std::uint8_t const zone = zoneIndex(phase);
    while (idx + 1 < k_phase_count && zoneIndex(static_cast<Phase>(idx + 1)) == zone) ++idx;
    return static_cast<Phase>(idx);
}

/// \brief The ego's inventory while `phase` is active (light suit throughout the course).
/// \detail k_name..k_room: {melee, none/ball_launcher, none, none, none} -- k_fire..k_room carry
///   the ball launcher (sidearm slot), granted on k_fire's own entry; k_shielded..k_boss..k_done
///   carry the pistol (sidearm), granted on k_shielded's entry the tick after the ego crosses
///   phaseAdvanceXMm(k_room); k_disc on carries the pistol AND the disc launcher S (small slot),
///   granted on k_disc's entry once the first shielded block took a hit -- neither is ever
///   replaced again, so k_disc through every parcours station (PLAN-tutorial-3d-parcours) and
///   k_done share one weapon set. Melee is never taught as a course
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
        case Phase::k_p_leave:
        case Phase::k_p_ski:
        case Phase::k_p_dash:
        case Phase::k_p_grind:
        case Phase::k_p_pipe:
        case Phase::k_p_speed:
        case Phase::k_p_height:
        case Phase::k_p_exit:
        case Phase::k_done:
            return {WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_disc_launcher_s,
                    WeaponType::k_none,  WeaponType::k_none,   WeaponType::k_none};
    }
    return {WeaponType::k_melee, WeaponType::k_none, WeaponType::k_none,
            WeaponType::k_none,  WeaponType::k_none, WeaponType::k_none};
}

/// \brief The equipped slot a grant or spawn selects for `phase`: 0 (melee) before k_fire, 1
///   (`k_weapon_1`) from k_fire through k_shielded and again from k_grenades on, 2
///   (`k_weapon_2`) for k_disc itself (so the newly-granted disc launcher is what fires first).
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

/// \brief A checkpoint volume: an axis-aligned box the ego must be inside, optionally while
///   moving at least `min_speed_mm_s`.
struct CourseCheckpoint {
    CoursePoint center;
    CoursePoint half_extents;
    /// Horizontal-and-vertical speed floor, mm/s; 0 means no speed requirement.
    double min_speed_mm_s = 0.0;
};

/// \brief The speed the speed gate demands: 25 m/s (90 km/h) -- comfortably past a light suit's
///   10 m/s run, reached by skiing the 32-degree drop into it, so the gate teaches "use the
///   terrain" (`csvs/unbound - movement.csv`: "jets are powerful but not overly economic,
///   meaning you have to use terrain for good speeds/heights").
inline constexpr double k_speed_gate_min_mm_s = 25000.0;

/// \brief How close (mm, horizontally) the ego must come to a zone's own `sectionSpawn` for the
///   checklist to switch to that zone: 30 m. Replaces the old "ego's x reached the zone's spawn
///   x", which has no meaning on a curved track.
inline constexpr double k_zone_arrival_radius_mm = 30000.0;

/// \brief The checkpoint `phase` completes at, or nullopt when it has no checkpoint.
/// \detail Only the eight parcours stations have one; every 2D phase returns nullopt and keeps
///   its own rule (phaseAdvanceXMm or a counter/event). Each box is a 16 m cube (`half_extents`
///   8000, 8000, 8000) unless noted. Centres, in phase order: k_p_leave (246000, 46000,
///   terrain + 8000); k_p_ski (216000, 116000, terrain + 8000); k_p_dash (156000, 180000,
///   terrain + 8000); k_p_grind (53000, 220000, terrain + 8000); k_p_pipe (-59000, 201000,
///   terrain + 8000); k_p_speed (-126000, 156000, terrain + 8000) with `min_speed_mm_s` =
///   k_speed_gate_min_mm_s; k_p_height (-180000, 68000, terrain + 14000) -- the beacon, whose
///   lower face is 6 m above the ground so a jump alone cannot enter it; k_p_exit (-190000, 8000,
///   terrain + 8000) beside the course's very first spawn. `terrain` is the baked map's height at
///   that (x, y), pinned by world/tutorial_map_test.cc, and is baked into these constants rather
///   than sampled -- the header must stay physics-free. Retune pass (developer decision
///   2026-09-12): every `terrain` value except k_p_leave's own (7000, unaffected by the track
///   roller retune) was re-derived from the regenerated maps/tutorial_source/gen_tutorial.py:
///   k_p_ski 2978, k_p_dash -2001, k_p_grind -5871, k_p_pipe -12543, k_p_speed -38755, k_p_height
///   4051, k_p_exit 18581 (all mm, rounded to the nearest millimetre). Follow-up retune pass
///   (developer decision 2026-09-12, after the pipe_<i> arcs' own yaw was corrected to run
///   tangent to the track instead of radially across it): k_p_grind's centre moved 3 m further
///   back along the track (lower theta, away from pipe_0) and k_p_pipe's centre 14 m further
///   forward (higher theta, away from pipe_3) -- the smallest whole-metre moves, on the same
///   corridor centreline, that leave both spawn points clear of every pipe_<i>'s own extrusion
///   boundary by at least 2 m (`structureTopMm`'s `k_arc` case in world/map_data.cpp otherwise
///   reads the arc as a full ring there and `spawnSurfaceHeight` resolves to the ring's own outer
///   top instead of the ground). Pure.
[[nodiscard]] std::optional<CourseCheckpoint> checkpointForPhase(Phase phase);

/// \brief Whether `point` is inside `box` (inclusive on every face). Pure.
[[nodiscard]] constexpr bool checkpointContains(CourseCheckpoint const& box, CoursePoint point) {
    auto const within = [](double value, double center, double half_extent) {
        double const delta = value - center;
        return (delta < 0.0 ? -delta : delta) <= half_extent;
    };
    return within(point.x_mm, box.center.x_mm, box.half_extents.x_mm) &&
           within(point.y_mm, box.center.y_mm, box.half_extents.y_mm) &&
           within(point.z_mm, box.center.z_mm, box.half_extents.z_mm);
}

}  // namespace unbound::tutorial
