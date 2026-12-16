/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "src/unbound/ui/tutorial_view.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"

// The tutorial course as one table: a row per phase with its texts, target zone, completion rule,
// entry effect, checklist group, the capabilities and HUD rows it reveals, the ego's inventory and
// its teaching popup. The director reads every per-phase fact from here; the shell reads the
// director's TutorialView.
namespace unbound::tutorial {

/// \brief The course's phases, in play order. The checklist shows one task per phase.
/// \detail k_name (the name dialog), k_move_left/k_move_right/k_step/k_bowl_exit/k_building/
///   k_gap (2D target zones), k_jump/k_ski (movement counters), k_melee (entry_1's box falls to
///   melee), k_fire (the revolver arrives), k_shoot_box (entry_2's box), k_shielded/k_disc
///   (entry_3's shielded box, the shield popup at k_disc), k_grenades (the targets behind room 3's
///   wall, the grenade popup), k_arena (entry_4 opens; target zone room_4), k_boss, the three view
///   phases, k_balcony (out of room 4 onto the north balcony),
///   k_roof (the marker over the roof edge), k_leg_a..k_leg_e (the five 3D movement legs: wall
///   ride to A, blast jump to B, ski to C, rubber bounce to D, grapple back to the roof), k_map
///   (pick a restart spot and a suit on the map screen), k_pipe (the pipe's mouth on the roof),
///   k_armory (ride the pipe down to the armory's top floor), k_booths (take a weapon or an armour
///   from a booth), k_bots (destroy each target bot in the hall once), k_loadout (open and close
///   the loadout screen), k_tunnel (the tunnel's mouth on the armory's ground floor), k_volcano
///   (through the tunnel to the crater floor), k_grab (take the CORE flag on the crater's rim),
///   k_capture (carry it to the own stand and capture), then k_done.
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
    k_melee,
    k_fire,
    k_shoot_box,
    k_shielded,
    k_disc,
    k_grenades,
    k_arena,
    k_boss,
    k_view_3d,
    k_view_third,
    k_view_first,
    k_balcony,
    k_roof,
    k_leg_a,
    k_leg_b,
    k_leg_c,
    k_leg_d,
    k_leg_e,
    k_map,
    k_pipe,
    k_armory,
    k_booths,
    k_bots,
    k_loadout,
    k_tunnel,
    k_volcano,
    k_grab,
    k_capture,
    k_done,
};

/// \brief Number of `Phase` values.
inline constexpr std::size_t k_phase_count = 38;

/// \brief How the active step completes; TutorialDirector::afterTick evaluates it once per tick.
/// \detail k_never: never (k_done). k_name_answered: TutorialAppState::name_answered.
///   k_in_zone: the ego's feet lie in the step's target zone (mapZoneContains, footprint and z
///   span). k_in_zone_after_wall_ride / k_in_zone_after_blast_jump /
///   k_in_zone_after_rubber_bounce / k_in_zone_after_grapple: the ego's feet lie in the step's
///   target zone AND the technique latch is set. The latch is false on the step's entry and after
///   every director (re)spawn of the ego; each tick it becomes nextTechniqueLatch(latch,
///   techniqueUsed(rule, ...), the ego grounded outside the target zone for
///   k_technique_clear_ground_ticks ticks) (tutorial/course.hpp) -- "the technique was used on the
///   flight that lands". k_jumped: a grounded->airborne transition with vz >= 3000 mm/s.
///   k_ski_ticks: >= k_ski_ticks_to_advance skiing ticks counted over the whole run. k_fired: an
///   ego FireEvent. k_group_cleared: every block of `blocker_group` destroyed.
///   k_group_hit_or_cleared: a DeployableDamageEvent on a block of `blocker_group` while this step
///   is active, or the group cleared. k_boss_dead: the boss's DeathEvent. k_view_not_side_2d /
///   k_view_first: TutorialAppState::view. k_view_third: every port enabled in
///   TutorialAppState::third_ports_enabled has been on screen (view k_third with that third_port)
///   on some tick since the step's entry; no enabled port at all holds at once. k_group_meleed:
///   every block of `blocker_group` destroyed; while the step is active, each ego MeleeSwingEvent
///   that meleeReachesBlock reports for a live block of that group marks it, and the next
///   beforeTick removes it (GameServer::removeDeployable) and marks it destroyed -- the tutor
///   acting outside the rules, the sim never damages a block by melee. k_spawn_picked: the director
///   accepted a pick (TutorialDirector::notePick) since this step's entry. k_booth_used: the
///   director applied a booth (weapon or armour) since this step's entry. k_bots_destroyed: every
///   bot of k_scripted_agents with RespawnPolicy::k_after_delay (tutorial/bots.hpp) died at least
///   once since the bots spawned (EntryEffect::k_spawn_bots). k_loadout_visited:
///   TutorialAppState::loadout_screen_visited. k_flag_grabbed: a FlagEvent of kind k_grabbed with
///   agent 0 (the ego) on a k_core_team flag since this step's entry. k_flag_captured: a FlagEvent
///   of kind k_captured with agent 0 since this step's entry.
enum class CompletionRule : std::uint8_t {
    k_never,
    k_name_answered,
    k_in_zone,
    k_in_zone_after_wall_ride,
    k_in_zone_after_blast_jump,
    k_in_zone_after_rubber_bounce,
    k_in_zone_after_grapple,
    k_jumped,
    k_ski_ticks,
    k_fired,
    k_group_cleared,
    k_group_hit_or_cleared,
    k_boss_dead,
    k_view_not_side_2d,
    k_view_third,
    k_view_first,
    /// Every block of `blocker_group` destroyed; while active, the tutor removes a live block of
    /// that group that an ego melee swing reaches (meleeReachesBlock).
    k_group_meleed,
    /// The director accepted a pick (TutorialDirector::notePick) since this step's entry.
    k_spawn_picked,
    /// The director applied a booth (weapon or armour) since this step's entry.
    k_booth_used,
    /// Every k_after_delay bot of k_scripted_agents died at least once since the bots spawned.
    k_bots_destroyed,
    /// TutorialAppState::loadout_screen_visited.
    k_loadout_visited,
    /// An ego (agent 0) k_grabbed FlagEvent on a k_core_team flag since this step's entry.
    k_flag_grabbed,
    /// An ego (agent 0) k_captured FlagEvent since this step's entry.
    k_flag_captured,
    /// The ego's feet lie in the step's target zone AND the dash latch is set: a tick on which the
    /// ego dashed (techniqueUsed) with its feet inside the "pipe_hole" course zone (the whole leaky
    /// pipe), since the step's entry or the last director (re)spawn (every K respawn and death
    /// respawn is one). Unlike the other technique rules, grounding outside the target does not
    /// clear the latch.
    k_in_zone_after_dash,
};

/// \brief Whether `rule` is one of the five technique rules (k_in_zone_after_wall_ride,
///   k_in_zone_after_blast_jump, k_in_zone_after_rubber_bounce, k_in_zone_after_grapple,
///   k_in_zone_after_dash). Pure.
[[nodiscard]] constexpr bool isTechniqueRule(CompletionRule rule) {
    return rule == CompletionRule::k_in_zone_after_wall_ride ||
           rule == CompletionRule::k_in_zone_after_blast_jump ||
           rule == CompletionRule::k_in_zone_after_rubber_bounce ||
           rule == CompletionRule::k_in_zone_after_grapple ||
           rule == CompletionRule::k_in_zone_after_dash;
}

/// \brief What entering a step does to the world, applied by the next beforeTick.
/// \detail k_grant_weapons: the ego's inventory becomes the row's `weapons` with `spawn_slot`
///   equipped (GameServer::setAgentWeapons). k_spawn_boss: the boss spawns at the anchor of the
///   spawn zone linked to "boss" with bossLoadout() and a fresh BossScript. k_open_group: every
///   live block of the row's `blocker_group` is removed (GameServer::removeDeployable) and marked
///   destroyed. k_spawn_bots: every k_after_delay bot of k_scripted_agents is assigned k_core_team
///   and spawned at its anchor with the tutorial spawn hold.
enum class EntryEffect : std::uint8_t {
    k_none,
    k_grant_weapons,
    k_spawn_boss,
    /// Removes every live block of the row's `blocker_group` and marks it destroyed.
    k_open_group,
    /// Every target bot is assigned k_core_team and spawned at its anchor with the spawn hold.
    k_spawn_bots,
};

/// \brief A capability or HUD row the course reveals; one bit each in an UnlockSet.
enum class Unlock : std::uint8_t {
    k_move,
    k_jump,
    k_ski,
    k_jet,
    k_fire,
    k_weapon_slot_1,
    k_weapon_select,
    k_view_toggle,
    k_throw_grenade,
    k_side_view,
    k_attach,
    k_melee_row,
    k_arm_row,
    k_energy_bar,
    k_health_bars,
    k_melee,
    k_teams,
    k_map_screen,
    k_loadout_screen,
    /// HUD flag markers (TutorialView::show_flags): from k_grab on.
    k_flags,
    k_count,
};

/// \brief A set of Unlock values, bit `u` for Unlock `u`.
using UnlockSet = std::uint32_t;

/// \brief The bit of `u`.
/// \pre u < Unlock::k_count.
[[nodiscard]] constexpr UnlockSet unlockBit(Unlock u) {
    return UnlockSet{1} << static_cast<unsigned>(u);
}

/// \brief Every Unlock bit set.
inline constexpr UnlockSet k_all_unlocks =
    (UnlockSet{1} << static_cast<unsigned>(Unlock::k_count)) - 1;

/// \brief One row of the course: everything the director and the shell need to know about a phase.
/// \detail `task`: the checklist text; `message`: the tutor's prompt (both may hold key
///   placeholders, ui::substituteKeyNames). `target_zone` empty = no target zone. `blocker_group`
///   is read by the k_group_* rules and by k_open_group (< k_blocker_group_count there).
///   `opens`/`closes` are applied on entering the step (see unlocksAt). `weapons`/`spawn_slot`: the
///   ego's inventory and equipped slot while the step is active, used by grants and respawns; every
///   `weapons` passes validateLoadout for the light, medium and heavy suits (only the melee, side
///   arm, small and arm positions are used) and `weapons[spawn_slot] != k_none`. `pickable`:
///   completing this row makes its target zone's linked spawn zone (CourseMap::respawn_after)
///   pickable on the map screen.
///   `popup`: the teaching popup shown while the step is active. `hint`: the row's failure hint
///   (may hold key placeholders), empty = none; shown as TutorialView::hint once the row's hint
///   condition was met during the step (TutorialDirector::afterTick). `weapons[k_arm]` is the arm
///   the row grants with k_grant_weapons and refills on every respawn.
struct Step {
    Phase phase = Phase::k_name;
    std::string_view task;
    std::string_view message;
    std::string_view target_zone;
    CompletionRule rule = CompletionRule::k_never;
    std::uint8_t blocker_group = 0;
    EntryEffect entry = EntryEffect::k_none;
    std::uint8_t task_group = 0;
    bool pickable = false;
    UnlockSet opens = 0;
    UnlockSet closes = 0;
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons{};
    std::uint8_t spawn_slot = 0;
    std::optional<ui::TutorialPopupKind> popup;
    std::string_view hint;
    /// The course zone a director (re)spawn of the ego faces while this step is active; empty =
    /// the row's target_zone (see faceZoneName).
    std::string_view face_zone;
    /// The text of the map sign that glows while this step is active (a k_text MapSign), empty =
    /// none: k_leg_a..k_leg_e "A".."E", k_pipe and k_armory "F".
    std::string_view sign;
};

namespace steps_detail {

/// \brief The melee-only inventory of the movement lessons.
inline constexpr std::array<weapon::WeaponType, k_inventory_slot_count> k_w0 = {
    weapon::WeaponType::k_sword, weapon::WeaponType::k_none, weapon::WeaponType::k_none,
    weapon::WeaponType::k_none,  weapon::WeaponType::k_none, weapon::WeaponType::k_none};
/// \brief Melee and the revolver.
inline constexpr std::array<weapon::WeaponType, k_inventory_slot_count> k_w1 = {
    weapon::WeaponType::k_sword, weapon::WeaponType::k_revolver, weapon::WeaponType::k_none,
    weapon::WeaponType::k_none,  weapon::WeaponType::k_none,     weapon::WeaponType::k_none};
/// \brief Melee, the revolver and the light disc launcher.
inline constexpr std::array<weapon::WeaponType, k_inventory_slot_count> k_w2 = {
    weapon::WeaponType::k_sword,
    weapon::WeaponType::k_revolver,
    weapon::WeaponType::k_disc_launcher_s,
    weapon::WeaponType::k_none,
    weapon::WeaponType::k_none,
    weapon::WeaponType::k_none};
/// \brief k_w2 with rubber impact grenades in the arm.
inline constexpr std::array<weapon::WeaponType, k_inventory_slot_count> k_w3 = {
    weapon::WeaponType::k_sword,
    weapon::WeaponType::k_revolver,
    weapon::WeaponType::k_disc_launcher_s,
    weapon::WeaponType::k_none,
    weapon::WeaponType::k_none,
    weapon::WeaponType::k_grenade_impact_rubber};
/// \brief k_w2 with the grappling hook in the arm.
inline constexpr std::array<weapon::WeaponType, k_inventory_slot_count> k_w4 = {
    weapon::WeaponType::k_sword,
    weapon::WeaponType::k_revolver,
    weapon::WeaponType::k_disc_launcher_s,
    weapon::WeaponType::k_none,
    weapon::WeaponType::k_none,
    weapon::WeaponType::k_grapple};

}  // namespace steps_detail

/// \brief The course, one row per Phase in Phase order.
inline constexpr std::array<Step, k_phase_count> k_steps = {{
    {.phase = Phase::k_name,
     .task = "Tell me your name",
     .message = "Welcome to unbound! Tell me who you are.",
     .rule = CompletionRule::k_name_answered,
     .task_group = 0,
     .weapons = steps_detail::k_w0,
     .spawn_slot = 0},
    {.phase = Phase::k_move_left,
     .task = "Move left",
     .message = "Walk left with {left} into the marked zone.",
     .target_zone = "move_left",
     .rule = CompletionRule::k_in_zone,
     .task_group = 0,
     .opens = unlockBit(Unlock::k_move),
     .weapons = steps_detail::k_w0,
     .spawn_slot = 0},
    {.phase = Phase::k_move_right,
     .task = "Move right",
     .message =
         "Now walk right with {right} into the marked zone. The mouse wheel zooms the view in and "
         "out.",
     .target_zone = "move_right",
     .rule = CompletionRule::k_in_zone,
     .task_group = 0,
     .weapons = steps_detail::k_w0,
     .spawn_slot = 0},
    {.phase = Phase::k_jump,
     .task = "Jump",
     .message = "Jump with {up}.",
     .rule = CompletionRule::k_jumped,
     .task_group = 0,
     .opens = unlockBit(Unlock::k_jump),
     .weapons = steps_detail::k_w0,
     .spawn_slot = 0},
    {.phase = Phase::k_step,
     .task = "Walk to the slope",
     .message = "Head right to the slope. There is a step in the way -- jump over it.",
     .target_zone = "step",
     .rule = CompletionRule::k_in_zone,
     .task_group = 0,
     .weapons = steps_detail::k_w0,
     .spawn_slot = 0},
    {.phase = Phase::k_ski,
     .task = "Ski down the slope",
     .message = "Hold {down} while going downhill to ski. Try it in the bowl below.",
     .rule = CompletionRule::k_ski_ticks,
     .task_group = 1,
     .opens = unlockBit(Unlock::k_ski),
     .weapons = steps_detail::k_w0,
     .spawn_slot = 0},
    {.phase = Phase::k_bowl_exit,
     .task = "Move on to the right",
     .message = "Play around as long as you like, then keep going right. Curious what pushes "
                "you around? F3 shows the force arrows.",
     .target_zone = "bowl_exit",
     .rule = CompletionRule::k_in_zone,
     .task_group = 1,
     .weapons = steps_detail::k_w0,
     .spawn_slot = 0},
    {.phase = Phase::k_building,
     .task = "Jet onto the building",
     .message = "That wall is too high to jump. Jump, then hold {jet} to fly up onto the roof.",
     .target_zone = "building",
     .rule = CompletionRule::k_in_zone,
     .task_group = 2,
     .opens = unlockBit(Unlock::k_jet) | unlockBit(Unlock::k_energy_bar),
     .weapons = steps_detail::k_w0,
     .spawn_slot = 0},
    {.phase = Phase::k_gap,
     .task = "Cross the valley",
     .message = "Ski down the ramp, take the kicker and hold {jet} at the top to reach the "
                "ledge. The wall is more than 50 m -- you cannot jet up it from the valley "
                "floor.",
     .target_zone = "gap",
     .rule = CompletionRule::k_in_zone,
     .task_group = 3,
     .weapons = steps_detail::k_w0,
     .spawn_slot = 0},
    {.phase = Phase::k_melee,
     .task = "Break the box",
     .message = "A box blocks the door. Hit it with {melee}.",
     .rule = CompletionRule::k_group_meleed,
     .blocker_group = 0,
     .task_group = 4,
     .opens = unlockBit(Unlock::k_melee) | unlockBit(Unlock::k_melee_row),
     .weapons = steps_detail::k_w0,
     .spawn_slot = 0},
    {.phase = Phase::k_fire,
     .task = "Fire the revolver",
     .message = "Here is a revolver -- it is yours now. Aim with the mouse and fire with {fire}: "
                "one shot per press. {slot1} also selects it.",
     .rule = CompletionRule::k_fired,
     .entry = EntryEffect::k_grant_weapons,
     .task_group = 4,
     .opens = unlockBit(Unlock::k_fire) | unlockBit(Unlock::k_weapon_slot_1) |
              unlockBit(Unlock::k_health_bars),
     .weapons = steps_detail::k_w1,
     .spawn_slot = 1},
    {.phase = Phase::k_shoot_box,
     .task = "Shoot the box",
     .message = "Another box bars the next door. Shoot it.",
     .rule = CompletionRule::k_group_cleared,
     .blocker_group = 1,
     .task_group = 4,
     .weapons = steps_detail::k_w1,
     .spawn_slot = 1},
    {.phase = Phase::k_shielded,
     .task = "Hit the shielded box",
     .message = "This box carries a shield. Hit it with the revolver.",
     .rule = CompletionRule::k_group_hit_or_cleared,
     .blocker_group = 2,
     .task_group = 4,
     .weapons = steps_detail::k_w1,
     .spawn_slot = 1},
    {.phase = Phase::k_disc,
     .task = "Destroy it with the disc launcher",
     .message = "Take the disc launcher on {slot2} and destroy that box.",
     .rule = CompletionRule::k_group_cleared,
     .blocker_group = 2,
     .entry = EntryEffect::k_grant_weapons,
     .task_group = 4,
     .opens = unlockBit(Unlock::k_weapon_select),
     .weapons = steps_detail::k_w2,
     .spawn_slot = 2,
     .popup = ui::TutorialPopupKind::k_shield},
    {.phase = Phase::k_grenades,
     .task = "Clear the targets behind the wall",
     .message = "Two targets hide behind the wall. Throw grenades over it with {throw}: hold to "
                "throw farther.",
     .rule = CompletionRule::k_group_cleared,
     .blocker_group = 3,
     .task_group = 4,
     .opens = unlockBit(Unlock::k_throw_grenade) | unlockBit(Unlock::k_arm_row),
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1,
     .popup = ui::TutorialPopupKind::k_grenades},
    {.phase = Phase::k_arena,
     .task = "Enter the last room",
     .message = "The door is open. Go through.",
     .target_zone = "room_4",
     .rule = CompletionRule::k_in_zone,
     .blocker_group = 4,
     .entry = EntryEffect::k_open_group,
     .task_group = 4,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_boss,
     .task = "Defeat the heavy",
     .message = "A heavy armor guards the exit. Take it down to leave the second dimension.",
     .rule = CompletionRule::k_boss_dead,
     .entry = EntryEffect::k_spawn_boss,
     .task_group = 5,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_view_3d,
     .task = "Press {toggle_view}: 3D view",
     .message = "Press {toggle_view} to see this world in 3D.",
     .rule = CompletionRule::k_view_not_side_2d,
     .task_group = 5,
     .opens = unlockBit(Unlock::k_view_toggle),
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_view_third,
     .task = "Press {toggle_view}: every third-person view",
     .message = "Press {toggle_view} to step through the third-person views: each press shows the "
                "next camera, and three are switched on by default. Look around with the mouse. "
                "Escape opens the config menu, where Graphics switches each third-person view on "
                "or off and moves its camera.",
     .rule = CompletionRule::k_view_third,
     .task_group = 5,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_view_first,
     .task = "Press {toggle_view}: first person",
     .message = "Press {toggle_view} once more and you are back in first person.",
     .rule = CompletionRule::k_view_first,
     .task_group = 5,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_balcony,
     .task = "Go out onto the balcony",
     .message = "Head out through the north door onto the balcony.",
     .target_zone = "balcony_north",
     .rule = CompletionRule::k_in_zone,
     .task_group = 6,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_roof,
     .task = "Get onto the roof",
     .message = "Now up: jet onto the roof, to the marker hanging over its edge.",
     .target_zone = "roof_edge",
     .rule = CompletionRule::k_in_zone,
     .task_group = 6,
     .pickable = true,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_leg_a,
     .task = "Ride the wall to pillar A",
     .message = "A wall runs north from the roof's east end to pillar A. Climb above its lower "
                "edge, then ride it low, well below its top: hold {down} and {forward} along "
                "the wall. Where it ends, let go of the keys and drop onto pillar A.",
     .target_zone = "pillar_a",
     .rule = CompletionRule::k_in_zone_after_wall_ride,
     .task_group = 7,
     .pickable = true,
     .opens = unlockBit(Unlock::k_attach),
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1,
     .hint = "You did not ride a wall on the way. Press {respawn} to try again from the roof.",
     .sign = "A"},
    {.phase = Phase::k_leg_b,
     .task = "Blast-jump to pillar B",
     .message = "Pillar B lies far to the west. The disc launcher is in your hand: fire it at "
                "your feet with {fire} as you jump with {up}, then hold {jet} all the way.",
     .target_zone = "pillar_b",
     .rule = CompletionRule::k_in_zone_after_blast_jump,
     .entry = EntryEffect::k_grant_weapons,
     .task_group = 7,
     .pickable = true,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 2,
     .hint = "That landing had no blast jump. Press {respawn} to try again from pillar A.",
     .sign = "B"},
    {.phase = Phase::k_leg_c,
     .task = "Ski to pillar C",
     .message = "Pillar C stands south across the valley. Ski down into it with {down}, let "
                "your speed carry you up the far side, and save your jet for the last climb to C.",
     .target_zone = "pillar_c",
     .rule = CompletionRule::k_in_zone,
     .task_group = 7,
     .pickable = true,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 2,
     .hint = "Out of energy in the valley? Ski downhill without jetting and keep the jet for "
             "the climb. Press {respawn} to go back to pillar B.",
     .sign = "C"},
    {.phase = Phase::k_leg_d,
     .task = "Bounce up to pillar D",
     .message = "Your arm now throws rubber grenades: where one bursts, the ground bounces you "
                "back up and the fall does not hurt. Throw one with {throw} onto one of the two "
                "raised pads between C and D, drop onto it and bounce up to pillar D.",
     .target_zone = "pillar_d",
     .rule = CompletionRule::k_in_zone_after_rubber_bounce,
     .entry = EntryEffect::k_grant_weapons,
     .task_group = 7,
     .pickable = true,
     .weapons = steps_detail::k_w3,
     .spawn_slot = 2,
     .hint = "You reached D without a rubber bounce. Press {respawn} to try again from pillar C.",
     .sign = "D"},
    {.phase = Phase::k_leg_e,
     .task = "Swing back to the roof",
     .message = "Your arm now holds a grappling hook. Stand in the middle of pillar D: from there "
                "the orb to the north is just in reach. Aim at it, hold {throw} and release to "
                "cast, swing north without jetting, and press {throw} again to let go over the "
                "roof.",
     .target_zone = "roof",
     .rule = CompletionRule::k_in_zone_after_grapple,
     .entry = EntryEffect::k_grant_weapons,
     .task_group = 7,
     .pickable = true,
     .weapons = steps_detail::k_w4,
     .spawn_slot = 2,
     .hint = "You reached the roof without the hook. Press {respawn} to try again from pillar D.",
     .sign = "E"},
    {.phase = Phase::k_map,
     .task = "Pick a restart spot on the map",
     .message = "Press {map} for the map. First pick a suit: 1 light, 2 medium, 3 heavy. Then "
                "click a pillar or the roof to restart from; you return to play. Press {respawn}: "
                "you start there in that suit, with that leg's tools. Redo the legs as often as "
                "you like.",
     .rule = CompletionRule::k_spawn_picked,
     .task_group = 7,
     .opens = unlockBit(Unlock::k_map_screen),
     .weapons = steps_detail::k_w4,
     .spawn_slot = 2,
     .popup = ui::TutorialPopupKind::k_map_screen,
     .face_zone = "pipe_mouth"},
    {.phase = Phase::k_pipe,
     .task = "Find the pipe",
     .message = "From the roof's south-west corner a leaky pipe -- the F -- runs down into the big "
                "building in the south-west: the armory. Go to its mouth.",
     .target_zone = "pipe_mouth",
     .rule = CompletionRule::k_in_zone,
     .task_group = 8,
     .weapons = steps_detail::k_w4,
     .spawn_slot = 2,
     .sign = "F"},
    {.phase = Phase::k_armory,
     .task = "Ride the pipe to the armory",
     .message = "Ride the pipe down. Its open quarter turns every few metres, and halfway down "
                "its floor is open: dash across that hole. Hold {forward} and double-tap {jet}. "
                "If you fall out, {respawn} takes you back to the roof.",
     .target_zone = "top_floor",
     .rule = CompletionRule::k_in_zone_after_dash,
     .task_group = 8,
     .pickable = true,
     .weapons = steps_detail::k_w4,
     .spawn_slot = 2,
     .hint = "You rode the pipe without a dash. Press {respawn} to try again from the "
             "roof.",
     .sign = "F"},
    {.phase = Phase::k_booths,
     .task = "Take a weapon from a booth",
     .message = "This is the armory. Step into a booth's outline to take what it shows. Side "
                "arms are on this floor; small, medium and large weapons on the floors stepping "
                "down to the west, each with its armour booth first in line -- bigger weapons "
                "need heavier armour. On the ground: grenades and mines by payload below the "
                "medium floor with the melee weapons in front, and turrets, rail gun, hook and "
                "arm guns along the west wall. The floors are open to the hall; jet up from "
                "there.",
     .rule = CompletionRule::k_booth_used,
     .entry = EntryEffect::k_spawn_bots,
     .task_group = 8,
     .weapons = steps_detail::k_w4,
     .spawn_slot = 2,
     .face_zone = "tunnel_entrance"},
    {.phase = Phase::k_bots,
     .task = "Destroy each target bot once",
     .message = "Six target bots fly in the hall: a heavy that hovers, two mediums taking turns, "
                "three lights that dash. Destroy each of them once -- try different weapons. They "
                "come back after a few seconds.",
     .rule = CompletionRule::k_bots_destroyed,
     .task_group = 8,
     .weapons = steps_detail::k_w4,
     .spawn_slot = 2,
     .face_zone = "bot_ring"},
    {.phase = Phase::k_loadout,
     .task = "Look at the loadout screen",
     .message = "All six down. Press {loadout} for the loadout screen: every weapon's damage per "
                "second, per hit and more, side by side. Build a loadout and pick it -- you get it "
                "on your next respawn ({respawn}). Booths still hand out single weapons.",
     .rule = CompletionRule::k_loadout_visited,
     .task_group = 8,
     .opens = unlockBit(Unlock::k_loadout_screen),
     .weapons = steps_detail::k_w4,
     .spawn_slot = 2,
     .popup = ui::TutorialPopupKind::k_loadout_screen,
     .face_zone = "tunnel_entrance"},
    {.phase = Phase::k_tunnel,
     .task = "Find the tunnel",
     .message = "A tunnel leads north under the hills from the armory's ground floor, at the "
                "hall's west end below the large-weapons floor. Find its entrance.",
     .target_zone = "tunnel_entrance",
     .rule = CompletionRule::k_in_zone,
     .task_group = 9,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 2},
    {.phase = Phase::k_volcano,
     .task = "Reach the volcano",
     .message = "Follow the tunnel to its end -- ski the half pipe if you like. It opens at the "
                "bottom of the volcano.",
     .target_zone = "volcano_bottom",
     .rule = CompletionRule::k_in_zone,
     .task_group = 9,
     .pickable = true,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 2},
    {.phase = Phase::k_grab,
     .task = "Take the CORE flag",
     .message = "The enemy flag stands on the crater's rim, high above. Climb the ledges and grab "
                "it.",
     .rule = CompletionRule::k_flag_grabbed,
     .task_group = 9,
     .opens = unlockBit(Unlock::k_flags),
     .weapons = steps_detail::k_w2,
     .spawn_slot = 2,
     .face_zone = "core_stand"},
    {.phase = Phase::k_capture,
     .task = "Capture it",
     .message = "Carry it home to your own flag, just north of where you started. If you die, the "
                "flag drops -- go back and get it.",
     .rule = CompletionRule::k_flag_captured,
     .task_group = 9,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 2,
     .face_zone = "deep_stand"},
    {.phase = Phase::k_done,
     .task = "",
     .message = "Flag captured -- the tutorial is complete! Free play is unlocked. Explore, or "
                "press Escape for the menu.",
     .rule = CompletionRule::k_never,
     .task_group = 9,
     .weapons = steps_detail::k_w4,
     .spawn_slot = 2,
     .popup = ui::TutorialPopupKind::k_complete},
}};

/// \brief True iff every row of k_steps sits at the index of its own phase.
[[nodiscard]] consteval bool stepsInPhaseOrder() {
    for (std::size_t i = 0; i < k_steps.size(); ++i) {
        if (k_steps[i].phase != static_cast<Phase>(i)) return false;
    }
    return true;
}
static_assert(k_steps.size() == k_phase_count && stepsInPhaseOrder(),
              "k_steps holds one row per Phase, in Phase order");

/// \brief The row of `phase`. Pure.
/// \pre phase < k_phase_count.
[[nodiscard]] constexpr Step const& step(Phase phase) {
    return k_steps[static_cast<std::size_t>(phase)];
}

/// \brief The unlocks in force while `phase` is active.
/// \detail Starts empty and folds the rows from k_name up to and including `phase`, in order:
///   set = (set | opens) & ~closes. Pure. (The director uses k_all_unlocks once completed.)
[[nodiscard]] constexpr UnlockSet unlocksAt(Phase phase) {
    UnlockSet set = 0;
    for (std::size_t i = 0; i <= static_cast<std::size_t>(phase); ++i) {
        set = (set | k_steps[i].opens) & ~k_steps[i].closes;
    }
    return set;
}

/// \brief The shell gates of an unlock set: each ui::TutorialGates field is true iff its
///   Unlock bit (same name) is set. Pure.
[[nodiscard]] constexpr ui::TutorialGates gatesFor(UnlockSet unlocks) {
    auto const has = [unlocks](Unlock u) { return (unlocks & unlockBit(u)) != 0; };
    ui::TutorialGates gates;
    gates.move = has(Unlock::k_move);
    gates.jump = has(Unlock::k_jump);
    gates.ski = has(Unlock::k_ski);
    gates.jet = has(Unlock::k_jet);
    gates.fire = has(Unlock::k_fire);
    gates.weapon_slot_1 = has(Unlock::k_weapon_slot_1);
    gates.weapon_select = has(Unlock::k_weapon_select);
    gates.view_toggle = has(Unlock::k_view_toggle);
    gates.throw_grenade = has(Unlock::k_throw_grenade);
    gates.side_view = has(Unlock::k_side_view);
    gates.attach = has(Unlock::k_attach);
    gates.melee = has(Unlock::k_melee);
    gates.map_screen = has(Unlock::k_map_screen);
    gates.loadout_screen = has(Unlock::k_loadout_screen);
    return gates;
}

/// \brief The map zone name `phase` completes in, or nullopt for a phase with another rule.
/// \detail step(phase).target_zone when non-empty: k_move_left "move_left", k_move_right
///   "move_right", k_step "step", k_bowl_exit "bowl_exit", k_building "building", k_gap "gap",
///   k_arena "room_4", k_balcony "balcony_north", k_roof "roof_edge", k_leg_a..k_leg_d
///   "pillar_a".."pillar_d", k_leg_e "roof", k_pipe "pipe_mouth", k_armory "top_floor", k_tunnel
///   "tunnel_entrance", k_volcano "volcano_bottom". Every other phase (k_map, k_booths, k_bots,
///   k_loadout, k_grab and k_capture among them): nullopt.
///   Pure.
[[nodiscard]] constexpr std::optional<std::string_view> targetZoneName(Phase phase) {
    std::string_view const zone = step(phase).target_zone;
    if (zone.empty()) return std::nullopt;
    return zone;
}

/// \brief The zone a respawn faces while `phase` is active: step(phase).face_zone when
///   non-empty, else targetZoneName(phase) (nullopt when that is empty too). k_map "pipe_mouth",
///   k_booths and k_loadout "tunnel_entrance", k_bots "bot_ring", k_grab "core_stand", k_capture
///   "deep_stand"; k_done nullopt. Pure.
[[nodiscard]] constexpr std::optional<std::string_view> faceZoneName(Phase phase) {
    std::string_view const zone = step(phase).face_zone;
    if (!zone.empty()) return zone;
    return targetZoneName(phase);
}

/// \brief The checklist group of `phase`, step(phase).task_group: 0 = k_name..k_step; 1 = k_ski,
///   k_bowl_exit; 2 = k_building; 3 = k_gap; 4 = k_melee..k_arena; 5 = k_boss..k_view_first; 6 =
///   k_balcony, k_roof; 7 = k_leg_a..k_leg_e, k_map; 8 = k_pipe, k_armory, k_booths, k_bots,
///   k_loadout; 9 = k_tunnel, k_volcano, k_grab, k_capture; k_done shares 9. Pure.
[[nodiscard]] constexpr std::uint8_t taskGroup(Phase phase) { return step(phase).task_group; }

/// \brief The earliest phase with `phase`'s taskGroup. Pure.
[[nodiscard]] constexpr Phase taskGroupStart(Phase phase) {
    auto idx = static_cast<std::uint8_t>(phase);
    std::uint8_t const group = taskGroup(phase);
    while (idx > 0 && taskGroup(static_cast<Phase>(idx - 1)) == group) --idx;
    return static_cast<Phase>(idx);
}

/// \brief The ego's inventory while `phase` is active, step(phase).weapons (the same set in
///   whichever suit the ego wears).
/// \detail k_name..k_melee: {sword, none...}; k_fire..k_shielded: {sword, revolver, none...} (the
///   revolver arrives on k_fire's entry); k_disc..k_leg_c: {sword, revolver, disc_launcher_s,
///   none...} (the disc launcher arrives on k_disc's entry); k_leg_d: the same with
///   k_grenade_impact_rubber in the arm; k_leg_e, k_map, k_pipe, k_armory, k_booths, k_bots
///   and k_loadout: the same with k_grapple in the arm; k_tunnel, k_volcano, k_grab and k_capture:
///   the disc launcher set with the arm k_none (the default throw, which game::armCanHandleFlag
///   accepts, so the ego can grab and capture); k_done: the k_grapple set again (free play); a
///   respawn uses it only while no booth or pick has stored tools (TutorialDirector's respawn
///   tools), and the body entering k_done keeps what it carried at the capture. Melee
///   always fills slot 0 (validateLoadout never allows an empty melee slot); k_melee teaches it on
///   entry_1's box. Every set passes validateLoadout for the light, medium and heavy suits. Pure.
[[nodiscard]] constexpr std::array<weapon::WeaponType, k_inventory_slot_count> weaponsForPhase(
    Phase phase) {
    return step(phase).weapons;
}

/// \brief The equipped slot a grant or spawn selects for `phase`, step(phase).spawn_slot: 0
///   (melee) before k_fire, 2 (`k_weapon_2`, the disc launcher) for k_disc and from k_leg_b on,
///   1 (`k_weapon_1`, the revolver) otherwise. Pure.
[[nodiscard]] constexpr std::uint8_t spawnSlotForPhase(Phase phase) {
    return step(phase).spawn_slot;
}

/// \brief Whether `phase` should let melee show in the weapons widget: unlocksAt(phase) holds
///   k_melee_row, true from k_melee on (the phase that teaches melee on entry_1's box). Pure.
[[nodiscard]] constexpr bool meleeVisibleForPhase(Phase phase) {
    return (unlocksAt(phase) & unlockBit(Unlock::k_melee_row)) != 0;
}

/// \brief Whether `phase` should let the arm (grenade) row show in the weapons widget:
///   unlocksAt(phase) holds k_arm_row, true from k_grenades on (the phase whose popup teaches the
///   grenades and opens the throw gate). Pure.
[[nodiscard]] constexpr bool armVisibleForPhase(Phase phase) {
    return (unlocksAt(phase) & unlockBit(Unlock::k_arm_row)) != 0;
}

/// \brief Whether the energy bar should show while `phase` is active: unlocksAt(phase) holds
///   k_energy_bar, true from k_building on (the first phase that unlocks the jet). Pure.
[[nodiscard]] constexpr bool energyBarVisibleForPhase(Phase phase) {
    return (unlocksAt(phase) & unlockBit(Unlock::k_energy_bar)) != 0;
}

/// \brief Whether the health and shield bars should show while `phase` is active:
///   unlocksAt(phase) holds k_health_bars, true from k_fire on (the first phase with a weapon in
///   hand). Pure.
[[nodiscard]] constexpr bool healthBarsVisibleForPhase(Phase phase) {
    return (unlocksAt(phase) & unlockBit(Unlock::k_health_bars)) != 0;
}

}  // namespace unbound::tutorial
