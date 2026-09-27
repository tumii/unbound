#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_table.hpp"

// The tutorial course as a phase table plus the names of the map zones it reacts to
// (PLAN-tutorial-course-zones). Every place the course cares about -- targets, respawn anchors,
// entrances to fill with blocks, the valley, the boss's spot -- is a named `k_course` zone (or a
// spawn zone linked to one) in maps/tutorial_source/tutorial.json, so the map maker reshapes the
// course in the editor without touching code. This header carries no world coordinate.
// Depends on physics:types (weapon::WeaponType, Loadout, DeployableState) and world (GameMap,
// zones).
namespace unbound::tutorial {

/// \brief The course's phases, in play order. The checklist shows one task per phase.
/// \detail k_name (the name dialog), k_move_left/k_move_right/k_step/k_bowl_exit/k_building/
///   k_gap (2D target zones), k_jump/k_ski (movement counters), k_fire (the pistol arrives),
///   k_blocks (blockers_1), k_shielded/k_disc (blockers_2, the shield popup at k_disc),
///   k_mixed/k_grenades (blockers_3, the grenade popup at k_grenades), k_arena (target zone),
///   k_boss, the three view phases, k_keys (the key walkthrough), the eight parcours stations
///   k_p_leave..k_p_exit, then k_done.
enum class Phase : std::uint8_t {
    k_name,
    k_move_left,
    k_move_right,
    k_jump,
    k_step,
    k_ski,
    k_bowl_exit,
    k_building,
    k_gap,
    k_fire,
    k_blocks,
    k_shielded,
    k_disc,
    k_mixed,
    k_grenades,
    k_arena,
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
inline constexpr std::size_t k_phase_count = 30;

/// \brief The last enemy's roster name: the one string constant the director passes to wherever
///   the boss's `PlayerTag` is built (app/session.cpp's `publish_local_tag`).
inline constexpr std::string_view k_boss_name = "BOSS_2D";

/// \brief Skiing ticks (any phase) k_ski needs before it completes.
inline constexpr std::int32_t k_ski_ticks_to_advance = 100;
/// \brief Consecutive grounded ticks inside the valley zone during k_gap before the valley hint.
inline constexpr std::int32_t k_valley_stuck_ticks = 100;

/// The server-assigned id the director spawns the scripted heavy on -- above any bot id
/// spawnBots mints (1..N).
inline constexpr std::uint64_t k_boss_agent_id = 100;
/// \brief The server-assigned id the tutor speaks as -- above the boss (100) and any bot id.
inline constexpr std::uint64_t k_tutor_agent_id = 101;

/// \brief The speed k_p_speed demands inside its zone: 25 m/s (90 km/h) -- comfortably past a
///   light suit's 10 m/s run, reached by skiing the drop into it (`csvs/unbound - movement.csv`:
///   "jets are powerful but not overly economic, meaning you have to use terrain for good
///   speeds/heights").
inline constexpr double k_speed_gate_min_mm_s = 25000.0;

/// \brief The name of the course zone whose linked spawn zone is the course's first respawn anchor.
inline constexpr std::string_view k_start_zone_name = "start";
/// \brief The name of the course zone whose linked spawn zone is where the boss spawns.
inline constexpr std::string_view k_boss_zone_name = "boss";
/// \brief The name of the course zone that is the valley for k_gap's stuck hint.
inline constexpr std::string_view k_valley_zone_name = "valley";
/// \brief Number of blocker groups (course zones the director fills with blocks).
inline constexpr std::size_t k_blocker_group_count = 3;

/// \brief The map zone name `phase` completes in, or nullopt for a phase with another rule.
/// \detail k_move_left "move_left", k_move_right "move_right", k_step "step", k_bowl_exit
///   "bowl_exit", k_building "building", k_gap "gap", k_arena "arena", k_p_leave..k_p_exit
///   "p_leave", "p_ski", "p_dash", "p_grind", "p_pipe", "p_speed", "p_height", "p_exit". Every
///   other phase: nullopt. Pure.
[[nodiscard]] constexpr std::optional<std::string_view> targetZoneName(Phase phase) {
    switch (phase) {
        case Phase::k_move_left:
            return "move_left";
        case Phase::k_move_right:
            return "move_right";
        case Phase::k_step:
            return "step";
        case Phase::k_bowl_exit:
            return "bowl_exit";
        case Phase::k_building:
            return "building";
        case Phase::k_gap:
            return "gap";
        case Phase::k_arena:
            return "arena";
        case Phase::k_p_leave:
            return "p_leave";
        case Phase::k_p_ski:
            return "p_ski";
        case Phase::k_p_dash:
            return "p_dash";
        case Phase::k_p_grind:
            return "p_grind";
        case Phase::k_p_pipe:
            return "p_pipe";
        case Phase::k_p_speed:
            return "p_speed";
        case Phase::k_p_height:
            return "p_height";
        case Phase::k_p_exit:
            return "p_exit";
        default:
            return std::nullopt;
    }
}

/// \brief "blockers_1", "blockers_2", "blockers_3" for group 0, 1, 2.
/// \pre group < k_blocker_group_count.
[[nodiscard]] constexpr std::string_view blockerZoneName(std::size_t group) {
    constexpr std::array<std::string_view, k_blocker_group_count> k_names = {
        "blockers_1", "blockers_2", "blockers_3"};
    return k_names[group];
}

/// \brief What a block in a blocker group is: a plain one-hit block or a shielded one.
enum class BlockKind : std::uint8_t { k_plain, k_shielded };

/// \brief The blocks group `group` is filled with, west to east: group 0 {plain, plain, plain},
///   group 1 {shielded}, group 2 {plain, shielded, plain, shielded}. Pure.
/// \pre group < k_blocker_group_count.
[[nodiscard]] std::span<BlockKind const> blockerSet(std::size_t group);

/// \brief Half of a block's x extent, mm.
inline constexpr double k_block_half_thickness_mm = 1000.0;
/// \brief A shielded block's hitpoints (current and max).
inline constexpr std::int32_t k_shielded_block_hitpoints = 60;
/// \brief A shielded block's shield (current and max): the suits' 500 in the armors CSV.
inline constexpr std::int32_t k_shielded_block_shield = 500;

/// \brief The deployables that fill blocker group `group` inside `box` (x/y) and `span` (z).
/// \detail n = blockerSet(group).size() blocks, in blockerSet order; block i has centre x =
///   box.min_x_mm + (i + 0.5) * (box.max_x_mm - box.min_x_mm) / n, centre y = the box's y midpoint,
///   centre z = the span's midpoint, half_extents (k_block_half_thickness_mm, half the box's y
///   size, half the span), yaw 0, team 0, owner 0, id 0 (GameServer::addDeployable mints ids).
///   Positions and extents are rounded to whole millimetres (the fixed-point state). Plain:
///   hitpoints 1/1, shield 0/0. Shielded: hitpoints k_shielded_block_hitpoints both, shield
///   k_shielded_block_shield both. Pure.
/// \pre group < k_blocker_group_count; box.max_x_mm - box.min_x_mm >= n * 2 *
///   k_block_half_thickness_mm (resolveCourseMap reports a narrower zone); span.min_mm <
///   span.max_mm.
[[nodiscard]] std::vector<DeployableState> blockerDeployables(std::size_t group,
                                                              RegionAabbMm const& box,
                                                              ZSpanMm const& span);

/// \brief The course as found in a map: indices into map.zones / map.spawn_zones, plus problems.
struct CourseMap {
    /// Per phase: index into map.zones of the zone named targetZoneName(phase).
    std::array<std::optional<std::size_t>, k_phase_count> target_zone{};
    /// Per phase: index into map.spawn_zones of the first spawn zone linked to target_zone.
    std::array<std::optional<std::size_t>, k_phase_count> respawn_after{};
    /// Per blocker group: index into map.zones of the zone named blockerZoneName(group).
    std::array<std::size_t, k_blocker_group_count> blocker_zone{};
    /// Index into map.zones of the zone named k_valley_zone_name.
    std::size_t valley_zone = 0;
    /// Index into map.spawn_zones of the first spawn zone linked to the "start" zone.
    std::size_t start_spawn = 0;
    /// Index into map.spawn_zones of the first spawn zone linked to the "boss" zone.
    std::size_t boss_spawn = 0;
    /// Empty iff the map carries a complete course; the indices above mean nothing otherwise.
    std::vector<std::string> problems;
};

/// \brief Finds every course zone and spawn zone the tutorial needs in `map`.
/// \detail target_zone[p] = index of the (first) zone named targetZoneName(p) (nullopt for
///   phases without one). respawn_after[p] = the first spawn zone (map order) whose zone_index is
///   target_zone[p], else nullopt. start_spawn/boss_spawn = the first spawn zone linked to the
///   zone named "start"/"boss". Required names, in this order: every targetZoneName in phase
///   order, then "start", "boss", "valley", "blockers_1".."blockers_3". One `problems` line per
///   defect; the checks run as passes in this order, each over the required names in that order:
///   (1) no zone with that name -> "course zone \"<name>\" missing"; (2) present but not
///   k_course -> "zone \"<name>\" is not a course zone"; (3) a target, valley or blocker zone
///   without z_span -> "course zone \"<name>\" needs a z span"; (4) a blocker zone whose footprint
///   AABB is narrower in x than n * 2 * k_block_half_thickness_mm (n = blockerSet size) ->
///   "course zone \"<name>\" is too narrow for its <n> blocks"; (5) no spawn zone linked to start
///   / boss -> "no spawn zone linked to \"start\"" / "no spawn zone linked to \"boss\"" (skipped
///   for a zone that is missing). A missing zone produces only its pass-1 line. Pure.
[[nodiscard]] CourseMap resolveCourseMap(GameMap const& map);

/// \brief The checklist group of `phase`: 0 = k_name..k_step; 1 = k_ski, k_bowl_exit; 2 =
///   k_building; 3 = k_gap; 4 = k_fire..k_arena; 5 = k_boss..k_keys; 6..13 = k_p_leave..k_p_exit
///   in order; k_done shares 13. Pure.
[[nodiscard]] constexpr std::uint8_t taskGroup(Phase phase) {
    auto const p = static_cast<std::uint8_t>(phase);
    if (p <= static_cast<std::uint8_t>(Phase::k_step)) return 0;
    if (p <= static_cast<std::uint8_t>(Phase::k_bowl_exit)) return 1;
    if (phase == Phase::k_building) return 2;
    if (phase == Phase::k_gap) return 3;
    if (p <= static_cast<std::uint8_t>(Phase::k_arena)) return 4;
    if (p <= static_cast<std::uint8_t>(Phase::k_keys)) return 5;
    if (phase == Phase::k_done) return 13;
    return static_cast<std::uint8_t>(6 + p - static_cast<std::uint8_t>(Phase::k_p_leave));
}

/// \brief The earliest phase with `phase`'s taskGroup. Pure.
[[nodiscard]] constexpr Phase taskGroupStart(Phase phase) {
    auto idx = static_cast<std::uint8_t>(phase);
    std::uint8_t const group = taskGroup(phase);
    while (idx > 0 && taskGroup(static_cast<Phase>(idx - 1)) == group) --idx;
    return static_cast<Phase>(idx);
}

/// \brief The ego's inventory while `phase` is active (light suit throughout the course).
/// \detail k_name..k_gap: {melee, none...}; k_fire..k_shielded: {melee, pistol, none...} (the
///   pistol arrives on k_fire's entry); k_disc..k_done: {melee, pistol, disc_launcher_s, none...}
///   (the disc launcher arrives on k_disc's entry). Melee always fills slot 0 (validateLoadout
///   never allows an empty melee slot) but is not taught as a course mechanic. Every set passes
///   validateLoadout for suit::SuitType::k_light. Pure.
[[nodiscard]] constexpr std::array<weapon::WeaponType, k_inventory_slot_count> weaponsForPhase(
    Phase phase) {
    auto const p = static_cast<std::uint8_t>(phase);
    if (p < static_cast<std::uint8_t>(Phase::k_fire)) {
        return {weapon::WeaponType::k_melee, weapon::WeaponType::k_none,
                weapon::WeaponType::k_none,  weapon::WeaponType::k_none,
                weapon::WeaponType::k_none,  weapon::WeaponType::k_none};
    }
    if (p < static_cast<std::uint8_t>(Phase::k_disc)) {
        return {weapon::WeaponType::k_melee, weapon::WeaponType::k_pistol,
                weapon::WeaponType::k_none,  weapon::WeaponType::k_none,
                weapon::WeaponType::k_none,  weapon::WeaponType::k_none};
    }
    return {weapon::WeaponType::k_melee,
            weapon::WeaponType::k_pistol,
            weapon::WeaponType::k_disc_launcher_s,
            weapon::WeaponType::k_none,
            weapon::WeaponType::k_none,
            weapon::WeaponType::k_none};
}

/// \brief The equipped slot a grant or spawn selects for `phase`: 0 (melee) before k_fire, 2
///   (`k_weapon_2`, the newly granted disc launcher) for k_disc, 1 (`k_weapon_1`, the pistol)
///   otherwise. Pure.
[[nodiscard]] constexpr std::uint8_t spawnSlotForPhase(Phase phase) {
    if (static_cast<std::uint8_t>(phase) < static_cast<std::uint8_t>(Phase::k_fire)) return 0;
    if (phase == Phase::k_disc) return 2;
    return 1;
}

/// \brief Whether `phase` should let melee show in the weapons widget: true from k_view_3d on,
///   where the course hands off to 3D. Pure.
[[nodiscard]] constexpr bool meleeVisibleForPhase(Phase phase) {
    return static_cast<std::uint8_t>(phase) >= static_cast<std::uint8_t>(Phase::k_view_3d);
}

/// \brief Whether `phase` should let the arm (grenade) row show in the weapons widget: true
///   from k_grenades on (the phase whose popup teaches the grenades and opens the throw gate).
///   Pure.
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
///   {k_sticky, k_impulse} (the behind-the-player branch alternates sticky kinetic grenades with
///   the shotgun). Satisfies validateLoadout.
[[nodiscard]] constexpr Loadout bossLoadout() {
    return Loadout{suit::SuitType::k_heavy,
                   {weapon::WeaponType::k_melee, weapon::WeaponType::k_shotgun,
                    weapon::WeaponType::k_grenade_launcher_s, weapon::WeaponType::k_disc_launcher_m,
                    weapon::WeaponType::k_mortar, weapon::WeaponType::k_grenade_sticky_impulse}};
}

}  // namespace unbound::tutorial
