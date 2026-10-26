#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/tutorial/steps.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/state/events.hpp"

// The tutorial course's map side: the names of the map zones it reacts to, the blocker groups,
// the boss's loadout and the agent ids. Every place the course cares about -- targets, respawn
// anchors, entrances to fill with blocks, the valley, the boss's spot -- is a named `k_course` zone
// (or a spawn zone linked to one) in the map maps/tutorial_source/gen_tutorial.py generates, so the
// map is reshaped there without touching code. This header carries no world coordinate.
namespace unbound::tutorial {

/// \brief The last enemy's roster name: the one string constant the director passes to wherever
///   the boss's `AgentIdentity` is built (app/session.cpp's `publish_local_tag`).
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

/// \brief The team the boss plays for: CORE (world/team_palette.hpp's team 1).
inline constexpr std::uint8_t k_core_team = 1;
/// \brief The team the ego plays for from its first spawn: DEEP (world/team_palette.hpp's team 2).
inline constexpr std::uint8_t k_deep_team = 2;

/// \brief The tutorial session's rules: rulesFor(ModeKind::k_roam) with team_count 2, so the ego
///   can play for DEEP and the boss and bots for CORE. Every other field is roam's. Pure.
[[nodiscard]] constexpr ModeRules tutorialModeRules() {
    ModeRules rules = rulesFor(ModeKind::k_roam);
    rules.team_count = 2;
    return rules;
}

/// \brief The speed a k_in_zone_at_speed step demands inside its zone: 25 m/s (90 km/h) --
/// comfortably past a
///   light suit's 10 m/s run, reached by skiing the drop into it.
inline constexpr double k_speed_gate_min_mm_s = 25000.0;

/// \brief The name of the course zone whose linked spawn zone is the course's first respawn anchor.
inline constexpr std::string_view k_start_zone_name = "start";
/// \brief The name of the course zone whose linked spawn zone is where the boss spawns.
inline constexpr std::string_view k_boss_zone_name = "boss";
/// \brief The name of the course zone that is the valley for k_gap's stuck hint.
inline constexpr std::string_view k_valley_zone_name = "valley";
/// \brief Number of blocker groups (course zones the director fills with blocks).
inline constexpr std::size_t k_blocker_group_count = 5;

/// \brief The tutorial's spawn hold, seconds: fixed, independent of respawn_delay_s, because
///   the course's pacing was built on it.
inline constexpr double k_tutorial_spawn_hold_s = 1.0;

/// \brief "entry_1", "entry_2", "entry_3", "grenade_targets", "entry_4" for group 0..4.
/// \pre group < k_blocker_group_count.
[[nodiscard]] constexpr std::string_view blockerZoneName(std::size_t group) {
    constexpr std::array<std::string_view, k_blocker_group_count> k_names = {
        "entry_1", "entry_2", "entry_3", "grenade_targets", "entry_4"};
    return k_names[group];
}

/// \brief What a block in a blocker group is: a plain one-hit block or a shielded one.
enum class BlockKind : std::uint8_t { k_plain, k_shielded };

/// \brief The blocks group `group` is filled with, west to east: group 0 {plain}, 1 {plain},
///   2 {shielded}, 3 {plain, shielded}, 4 {plain}. Pure.
/// \pre group < k_blocker_group_count.
[[nodiscard]] std::span<BlockKind const> blockerSet(std::size_t group);

/// \brief Half of a block's x extent, mm.
inline constexpr double k_block_half_thickness_mm = 1000.0;
/// \brief A shielded block's hitpoints (current and max).
inline constexpr std::int32_t k_shielded_block_hitpoints = 60;
/// \brief A shielded block's shield (current and max): the suits' 500.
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

/// \brief Whether the melee swing `swing` of an agent wearing `suit` with melee weapon `melee`
///   reaches `block`.
/// \detail p = swing.position raised by suitCapsule(suit).heightMm() / 2 (the capsule centre);
///   f = aimDirFromYawPitch(yawFromQuantum(swing.yaw), pitchFromQuantum(swing.pitch)); q = the
///   point of the block's box (centre +- half_extents; its yaw is 0 for every block the tutorial
///   places) nearest to p; v = q - p. True iff |v| <= meleeOf(melee).range and (|v| < 1 mm or
///   dot(f, v) >= meleeOf(melee).half_angle_cos * |v|). So a block out of reach, behind the
///   swing or outside its arc is not reached; a block overlapping the capsule centre always is.
///   Pure.
/// \pre `melee` is a melee weapon (meleeOf has a row); block.spawn.yaw == 0.
[[nodiscard]] bool meleeReachesBlock(MeleeSwingEvent const& swing, suit::SuitType suit,
                                     weapon::WeaponType melee, DeployableState const& block);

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
///   order, then "start", "boss", "valley", then blockerZoneName(0..4) ("entry_1", "entry_2",
///   "entry_3", "grenade_targets", "entry_4"). One `problems` line per
///   defect; the checks run as passes in this order, each over the required names in that order:
///   (1) no zone with that name -> "course zone \"<name>\" missing"; (2) present but not
///   k_course -> "zone \"<name>\" is not a course zone"; (3) a target, valley or blocker zone
///   without z_span -> "course zone \"<name>\" needs a z span"; (4) a blocker zone whose footprint
///   AABB is narrower in x than n * 2 * k_block_half_thickness_mm (n = blockerSet size) ->
///   "course zone \"<name>\" is too narrow for its <n> blocks"; (5) no spawn zone linked to start
///   / boss -> "no spawn zone linked to \"start\"" / "no spawn zone linked to \"boss\"" (skipped
///   for a zone that is missing). A missing zone produces only its pass-1 line. Pure.
[[nodiscard]] CourseMap resolveCourseMap(GameMap const& map);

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
