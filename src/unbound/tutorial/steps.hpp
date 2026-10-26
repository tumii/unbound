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
// its teaching popup. The director and the shell read every per-phase fact from here.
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

/// \brief How the active step completes; TutorialDirector::afterTick evaluates it once per tick.
/// \detail k_never: never (k_done). k_name_answered: TutorialAppState::name_answered.
///   k_in_zone: the ego's feet lie in the step's target zone (mapZoneContains, footprint and z
///   span); k_in_zone_after_dash / k_in_zone_after_wall_ride / k_in_zone_at_speed: in the zone
///   AND, since the step's entry, a dash flash / a ski_locked tick was seen, or AND the ego's
///   speed >= k_speed_gate_min_mm_s. k_jumped: a grounded->airborne transition with vz >= 3000
///   mm/s. k_ski_ticks: >= k_ski_ticks_to_advance skiing ticks counted over the whole run.
///   k_fired: an ego FireEvent. k_group_cleared: every block of `blocker_group` destroyed.
///   k_group_hit_or_cleared: a DeployableDamageEvent on a block of `blocker_group` while this step
///   is active, or the group cleared. k_boss_dead: the boss's DeathEvent. k_view_not_side_2d /
///   k_view_third / k_view_first: TutorialAppState::view. k_keys_configured:
///   TutorialAppState::keys_configured. k_group_meleed: every block of `blocker_group` destroyed;
///   while the step is active, each ego MeleeSwingEvent that meleeReachesBlock reports for a live
///   block of that group marks it, and the next beforeTick removes it
///   (GameServer::removeDeployable) and marks it destroyed -- the tutor acting outside the rules,
///   the sim never damages a block by melee.
enum class CompletionRule : std::uint8_t {
    k_never,
    k_name_answered,
    k_in_zone,
    k_in_zone_after_dash,
    k_in_zone_after_wall_ride,
    k_in_zone_at_speed,
    k_jumped,
    k_ski_ticks,
    k_fired,
    k_group_cleared,
    k_group_hit_or_cleared,
    k_boss_dead,
    k_view_not_side_2d,
    k_view_third,
    k_view_first,
    k_keys_configured,
    /// Every block of `blocker_group` destroyed; while active, the tutor removes a live block of
    /// that group that an ego melee swing reaches (meleeReachesBlock).
    k_group_meleed,
};

/// \brief What entering a step does to the world, applied by the next beforeTick.
/// \detail k_grant_weapons: the ego's inventory becomes the row's `weapons` with `spawn_slot`
///   equipped (GameServer::setAgentWeapons). k_spawn_boss: the boss spawns at the anchor of the
///   spawn zone linked to "boss" with bossLoadout() and a fresh BossScript. k_open_group: every
///   live block of the row's `blocker_group` is removed (GameServer::removeDeployable) and marked
///   destroyed.
enum class EntryEffect : std::uint8_t {
    k_none,
    k_grant_weapons,
    k_spawn_boss,
    /// Removes every live block of the row's `blocker_group` and marks it destroyed.
    k_open_group,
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
///   `weapons` passes validateLoadout for the light suit and `weapons[spawn_slot] != k_none`.
///   `popup`: the teaching popup shown while the step is active.
struct Step {
    Phase phase = Phase::k_name;
    std::string_view task;
    std::string_view message;
    std::string_view target_zone;
    CompletionRule rule = CompletionRule::k_never;
    std::uint8_t blocker_group = 0;
    EntryEffect entry = EntryEffect::k_none;
    std::uint8_t task_group = 0;
    UnlockSet opens = 0;
    UnlockSet closes = 0;
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons{};
    std::uint8_t spawn_slot = 0;
    std::optional<ui::TutorialPopupKind> popup;
};

namespace steps_detail {

/// \brief The melee-only inventory of the movement lessons.
inline constexpr std::array<weapon::WeaponType, k_inventory_slot_count> k_w0 = {
    weapon::WeaponType::k_melee, weapon::WeaponType::k_none, weapon::WeaponType::k_none,
    weapon::WeaponType::k_none,  weapon::WeaponType::k_none, weapon::WeaponType::k_none};
/// \brief Melee and the pistol.
inline constexpr std::array<weapon::WeaponType, k_inventory_slot_count> k_w1 = {
    weapon::WeaponType::k_melee, weapon::WeaponType::k_pistol, weapon::WeaponType::k_none,
    weapon::WeaponType::k_none,  weapon::WeaponType::k_none,   weapon::WeaponType::k_none};
/// \brief Melee, the pistol and the light disc launcher.
inline constexpr std::array<weapon::WeaponType, k_inventory_slot_count> k_w2 = {
    weapon::WeaponType::k_melee,
    weapon::WeaponType::k_pistol,
    weapon::WeaponType::k_disc_launcher_s,
    weapon::WeaponType::k_none,
    weapon::WeaponType::k_none,
    weapon::WeaponType::k_none};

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
     .message = "Now walk right with {right} into the marked zone.",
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
    {.phase = Phase::k_fire,
     .task = "Fire the pistol",
     .message = "You picked up a pistol. Aim with the mouse and fire with {fire}. {slot1} "
                "also selects it.",
     .rule = CompletionRule::k_fired,
     .entry = EntryEffect::k_grant_weapons,
     .task_group = 4,
     .opens = unlockBit(Unlock::k_fire) | unlockBit(Unlock::k_weapon_slot_1) |
              unlockBit(Unlock::k_health_bars),
     .weapons = steps_detail::k_w1,
     .spawn_slot = 1},
    {.phase = Phase::k_blocks,
     .task = "Shoot the blocks",
     .message = "Three blocks bar the entrance. Shoot them down.",
     .rule = CompletionRule::k_group_cleared,
     .blocker_group = 0,
     .task_group = 4,
     .weapons = steps_detail::k_w1,
     .spawn_slot = 1},
    {.phase = Phase::k_shielded,
     .task = "Hit the shielded block",
     .message = "This block carries a shield. Hit it with the pistol.",
     .rule = CompletionRule::k_group_hit_or_cleared,
     .blocker_group = 1,
     .task_group = 4,
     .weapons = steps_detail::k_w1,
     .spawn_slot = 1},
    {.phase = Phase::k_disc,
     .task = "Destroy it with the disc launcher",
     .message = "Take the disc launcher on {slot2} and destroy that block.",
     .rule = CompletionRule::k_group_cleared,
     .blocker_group = 1,
     .entry = EntryEffect::k_grant_weapons,
     .task_group = 4,
     .opens = unlockBit(Unlock::k_weapon_select),
     .weapons = steps_detail::k_w2,
     .spawn_slot = 2,
     .popup = ui::TutorialPopupKind::k_shield},
    {.phase = Phase::k_mixed,
     .task = "Hit the last barrier",
     .message = "Blocks, some shielded, bar the last entrance. Hit one.",
     .rule = CompletionRule::k_group_hit_or_cleared,
     .blocker_group = 2,
     .task_group = 4,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_grenades,
     .task = "Clear the barrier",
     .message = "Throw grenades with {throw}, or use your guns. Clear every block.",
     .rule = CompletionRule::k_group_cleared,
     .blocker_group = 2,
     .task_group = 4,
     .opens = unlockBit(Unlock::k_throw_grenade) | unlockBit(Unlock::k_arm_row),
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1,
     .popup = ui::TutorialPopupKind::k_grenades},
    {.phase = Phase::k_arena,
     .task = "Enter the arena",
     .message = "The way is clear. Head into the next room.",
     .target_zone = "arena",
     .rule = CompletionRule::k_in_zone,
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
     .opens = unlockBit(Unlock::k_view_toggle) | unlockBit(Unlock::k_side_view) |
              unlockBit(Unlock::k_melee_row),
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_view_third,
     .task = "Press {toggle_view}: third person",
     .message = "Press {toggle_view} for the third-person view. Look around with the mouse.",
     .rule = CompletionRule::k_view_third,
     .task_group = 5,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_view_first,
     .task = "Press {toggle_view}: first person",
     .message = "Press {toggle_view} again for first person.",
     .rule = CompletionRule::k_view_first,
     .task_group = 5,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_keys,
     .task = "Set up your keys",
     .message = "Last thing: your controls. Keep the recommended keys, or press your own -- "
                "{chat} still opens chat if you want to say something.",
     .rule = CompletionRule::k_keys_configured,
     .task_group = 5,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_p_leave,
     .task = "Leave the base",
     .message = "The way home is a half circle around the valley. Head north out of the "
                "arena and fly through the marker.",
     .target_zone = "p_leave",
     .rule = CompletionRule::k_in_zone,
     .task_group = 6,
     .closes = unlockBit(Unlock::k_side_view),
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_p_ski,
     .task = "Ski the hills",
     .message = "Hold {down} going downhill -- gravity is your engine out here. Follow the "
                "markers.",
     .target_zone = "p_ski",
     .rule = CompletionRule::k_in_zone,
     .task_group = 7,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_p_dash,
     .task = "Dash over the wall",
     .message = "That wall is too tall to jump. Tap a direction twice and hold {jet} to dash "
                "over it.",
     .target_zone = "p_dash",
     .rule = CompletionRule::k_in_zone_after_dash,
     .task_group = 8,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_p_grind,
     .task = "Grind the wall",
     .message = "Ski into the long wall and keep {down} held to ride its face. Let go and "
                "you drop.",
     .target_zone = "p_grind",
     .rule = CompletionRule::k_in_zone_after_wall_ride,
     .task_group = 9,
     .opens = unlockBit(Unlock::k_attach),
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_p_pipe,
     .task = "Ride the pipe",
     .message = "Drop into the pipe and ride the walls. Keep your speed.",
     .target_zone = "p_pipe",
     .rule = CompletionRule::k_in_zone,
     .task_group = 10,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_p_speed,
     .task = "Hit the speed gate",
     .message = "Use the whole hill: you need 90 km/h through this one.",
     .target_zone = "p_speed",
     .rule = CompletionRule::k_in_zone_at_speed,
     .task_group = 11,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_p_height,
     .task = "Reach the beacon",
     .message = "The last marker is up in the air. Jet.",
     .target_zone = "p_height",
     .rule = CompletionRule::k_in_zone,
     .task_group = 12,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_p_exit,
     .task = "Get home",
     .message = "There is your spawn. Fly through the last marker and the tutorial is done.",
     .target_zone = "p_exit",
     .rule = CompletionRule::k_in_zone,
     .task_group = 13,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
    {.phase = Phase::k_done,
     .task = "",
     .message = "Part 1 complete -- free play is unlocked. Explore, or press Escape for "
                "the menu.",
     .rule = CompletionRule::k_never,
     .task_group = 13,
     .weapons = steps_detail::k_w2,
     .spawn_slot = 1},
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
    return gates;
}

/// \brief The map zone name `phase` completes in, or nullopt for a phase with another rule.
/// \detail step(phase).target_zone when non-empty: k_move_left "move_left", k_move_right
///   "move_right", k_step "step", k_bowl_exit "bowl_exit", k_building "building", k_gap "gap",
///   k_arena "arena", k_p_leave..k_p_exit "p_leave", "p_ski", "p_dash", "p_grind", "p_pipe",
///   "p_speed", "p_height", "p_exit". Every other phase: nullopt. Pure.
[[nodiscard]] constexpr std::optional<std::string_view> targetZoneName(Phase phase) {
    std::string_view const zone = step(phase).target_zone;
    if (zone.empty()) return std::nullopt;
    return zone;
}

/// \brief The checklist group of `phase`, step(phase).task_group: 0 = k_name..k_step; 1 = k_ski,
///   k_bowl_exit; 2 = k_building; 3 = k_gap; 4 = k_fire..k_arena; 5 = k_boss..k_keys; 6..13 =
///   k_p_leave..k_p_exit in order; k_done shares 13. Pure.
[[nodiscard]] constexpr std::uint8_t taskGroup(Phase phase) { return step(phase).task_group; }

/// \brief The earliest phase with `phase`'s taskGroup. Pure.
[[nodiscard]] constexpr Phase taskGroupStart(Phase phase) {
    auto idx = static_cast<std::uint8_t>(phase);
    std::uint8_t const group = taskGroup(phase);
    while (idx > 0 && taskGroup(static_cast<Phase>(idx - 1)) == group) --idx;
    return static_cast<Phase>(idx);
}

/// \brief The ego's inventory while `phase` is active (light suit throughout the course),
///   step(phase).weapons.
/// \detail k_name..k_gap: {melee, none...}; k_fire..k_shielded: {melee, pistol, none...} (the
///   pistol arrives on k_fire's entry); k_disc..k_done: {melee, pistol, disc_launcher_s, none...}
///   (the disc launcher arrives on k_disc's entry). Melee always fills slot 0 (validateLoadout
///   never allows an empty melee slot) but is not taught as a course mechanic. Every set passes
///   validateLoadout for suit::SuitType::k_light. Pure.
[[nodiscard]] constexpr std::array<weapon::WeaponType, k_inventory_slot_count> weaponsForPhase(
    Phase phase) {
    return step(phase).weapons;
}

/// \brief The equipped slot a grant or spawn selects for `phase`, step(phase).spawn_slot: 0
///   (melee) before k_fire, 2 (`k_weapon_2`, the newly granted disc launcher) for k_disc, 1
///   (`k_weapon_1`, the pistol) otherwise. Pure.
[[nodiscard]] constexpr std::uint8_t spawnSlotForPhase(Phase phase) {
    return step(phase).spawn_slot;
}

/// \brief Whether `phase` should let melee show in the weapons widget: unlocksAt(phase) holds
///   k_melee_row, true from k_view_3d on, where the course hands off to 3D. Pure.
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
