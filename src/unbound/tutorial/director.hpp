/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/server/game_server.hpp"
#include "src/unbound/tutorial/app_state.hpp"
#include "src/unbound/tutorial/boss.hpp"
#include "src/unbound/tutorial/bots.hpp"
#include "src/unbound/tutorial/course.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/events.hpp"

// The tutorial course's phase machine, run by the local physics
// thread between ticks -- the only place the course's own scripted world changes (spawns, weapon
// grants, respawns, the blocks, the boss, the tutor's chat lines) enter the simulation. Every
// place it reacts to is a named course zone in the map (tutorial/course.hpp's
// resolveCourseMap); tutorial/boss.hpp holds the boss's own script, tutorial/bots.hpp the roster
// and the target bots' scripts.
namespace unbound::tutorial {

/// \brief The tutorial's phase machine, run by the local physics thread between ticks.
/// \detail Owns the phase, the completion counters, the respawn anchor, the boss script state,
///   the blocker ids it placed and the queue of chat lines the tutor wants posted. Deterministic
///   given the server's state, the map and the inputs it is shown; reads no clock, no config, no
///   devices.
class TutorialDirector {
   public:
    /// \brief A director at k_name that has placed nothing yet: resolves the course from `*map`
    ///   (resolveCourseMap), sets the respawn anchor to the start spawn zone and builds
    ///   the initial k_name view (view() is valid before any tick).
    /// \pre respawn_delay_s >= 0; map != nullptr, outlives the director, and
    ///   resolveCourseMap(*map).problems is empty.
    TutorialDirector(double respawn_delay_s, GameMap const* map);

    /// \brief Runs BEFORE `server.tick()`.
    /// \detail First call: the tutor becomes a spectator, the ego is assigned k_deep_team and
    ///   spawned at the start anchor (the first spawn zone linked to "start", through
    ///   makeSpawnState, so the spawn zone's z span applies), every blocker group's
    ///   blockerDeployables (inside that zone's footprint AABB and z span) is added with
    ///   GameServer::addDeployable, and the k_name line is queued. Every call: first removes
    ///   (GameServer::removeDeployable) and marks destroyed every block the last afterTick found
    ///   reached by an ego melee swing during a k_group_meleed step, then applies a pending
    ///   phase-entry effect (k_grant_weapons is setAgentWeapons(0, row.weapons, row.spawn_slot),
    ///   then setAgentArm(0, row.weapons[k_arm]): k_fire grants the revolver, k_disc the disc
    ///   launcher in slot 2, k_leg_b the disc launcher in hand, k_leg_d the rubber grenade arm,
    ///   k_leg_e the grapple arm, each arm with a full pouch; k_boss assigns the boss k_core_team
    ///   and spawns it at the anchor of the spawn zone linked to "boss"; blocks stay team 0;
    ///   k_open_group removes the row's blocker group's live blocks), respawns a dead ego at the
    ///   current respawn anchor once the delay has elapsed, and feeds a live boss its scripted
    ///   input aimed at the ego. Every (re)spawn of the ego, the first included, uses the respawn
    ///   suit and tools (notePick; before any accepted pick: the light suit and the active row's
    ///   weapons and spawn_slot): the body is made with Loadout{respawn suit, tools' weapons},
    ///   then setAgentWeapons(0, tools' weapons, tools' spawn_slot) and setAgentArm(0, tools'
    ///   weapons[k_arm]), so the pouch is full for that suit, and the technique latch clears --
    ///   in this beforeTick, so before the respawn tick's afterTick; every (re)spawn of the ego
    ///   increments view().respawn_generation and sets respawn_yaw_rad (TutorialView): from
    ///   the footprint anchor of the director's current respawn spawn zone (the start
    ///   spawn zone, then the row's CourseMap::respawn_after zone on each phase advance that has
    ///   one, then the zone of an accepted map pick), the zone the body is placed at, toward the
    ///   footprint AABB centre of CourseMap::face_zone[active phase]; both published by that tick's
    ///   afterTick. On the first call, and on every later call after pickableSpawnZones() changed,
    ///   the server's zone owners become setZoneOwners(pickableZoneOwners(map,
    ///   pickableSpawnZones())). The respawned body is not grounded on its respawn tick:
    ///   makeSpawnState places its feet k_spawn_height_above_ground_mm above the anchor's surface
    ///   (a flying start). Booths: every booth the last afterTick queued is applied in queue order
    ///   (nothing while the ego has no body; the queue then empties). With `set` = the ego's
    ///   spawn.loadout.weapons whose k_arm entry is spawn.arm_weapon (k_none for
    ///   weapon::k_default_arm_throw) and its current slot: a weapon booth (k_weapon or
    ///   k_arm_weapon; a k_arm_weapon booth always goes to the arm) runs boothEquip(booth,
    ///   ego suit, set, slot); refused, nothing changes and one tutor line names the reason
    ///   (k_needs_medium: "The <suit::name, lowercase> suit has no place for a medium weapon. Take
    ///   the medium armour on this floor first."; k_needs_heavy for the protector: "Only the heavy
    ///   suit carries the protector. The heavy armour is on the large-weapons floor."; any other
    ///   k_needs_heavy: "Only the heavy suit carries large weapons. The heavy armour is on this
    ///   floor."); applied to the arm, setAgentArm(0, booth.weapon) (a full pouch; when the ego
    ///   holds the arm slot, setAgentWeapons first moves it to defaultSpawnSlot of its weapons);
    ///   applied elsewhere, setAgentWeapons(0, result with the ego's own k_arm entry, result
    ///   slot). An armour booth runs suitSwapWeapons(set, booth.suit, slot) and
    ///   setAgentSuit(0, booth.suit, result, result slot) (in place, full armor, energy and
    ///   pouch). Each applied booth satisfies k_booth_used and makes the respawn suit the ego's
    ///   suit and the respawn tools the ego's resulting set (loadout form) and slot; those tools
    ///   survive later anchor moves until the next booth or accepted pick. Each applied booth
    ///   also raises boothPopup(booth) when set, then k_laser_aim when
    ///   boothRaisesLaserPopup(booth) (afterTick's popup queue); a refused one raises
    ///   nothing.
    ///   Target bots: k_booths' entry (EntryEffect::k_spawn_bots) assigns every k_after_delay bot
    ///   of k_scripted_agents k_core_team and spawns it with its roster loadout through
    ///   makeSpawnStateOnSurface and a spawn hold of k_tutorial_spawn_hold_s: the heavy and the
    ///   mediums at their zones' footprint anchors, the lights at ringPoint(ring centre, 0 / 2 / 4)
    ///   (0, 120 and 240 degrees) about the "bot_ring" zone's footprint anchor. A bot's anchor z
    ///   (and the ring centre's) is the map's top terrain layer there (the hall's floor, not the
    ///   roof above it); a bot spawns with its feet on its anchor (no flying start). From then on
    ///   every call drives the live bots (setInput): the heavy with hoverInput (protector_target 3
    ///   m from its anchor toward +x), the mediums with pairInputs, the lights with ringInputs, a
    ///   dead bot passed as null. A dead bot counts down k_bot_respawn_s (independent of the
    ///   session respawn delay the constructor takes) and then respawns at its
    ///   anchor the same way, its own script part reset (the heavy's HoverScript, a light's ring
    ///   target back to its start point; the mediums' shared script is kept).
    ///   Loadout picks: every call compares `app_state.loadout_picks` with the value the previous
    ///   call saw (0 before the first call) and remembers it. When it differs while the loadout
    ///   gate is open (unlocksAt(active phase) holds Unlock::k_loadout_screen, or completed), the
    ///   respawn suit becomes `app_state.pending_loadout.suit` and the respawn tools
    ///   `app_state.pending_loadout.weapons` with slot defaultSpawnSlot of those weapons, kept on
    ///   anchor moves like a booth's; this is checked before this call's respawn, so a respawn
    ///   due in the same call already uses them. A change seen while the gate is closed has no
    ///   effect, then or later. Nothing moves now: the next director respawn (death or K) uses
    ///   them, until the next booth, accepted pick or changed loadout_picks.
    ///   Popups: drops from the popup queue every kind `app_state.popups_dismissed` holds (before
    ///   any other effect of this call).
    /// \pre Called between ticks (GameServer::setConstraint's discipline), exactly once per
    ///   tick, before afterTick for that tick.
    void beforeTick(GameServer& server, TutorialAppState const& app_state);

    /// \brief Runs AFTER `server.tick()`: evaluates the active phase's completion rule against
    ///   `server.state()` and `events`, advances at most one phase per tick (queuing that phase's
    ///   chat lines), and refreshes view().
    /// \detail Completion rules (steps.hpp's CompletionRule): k_name on
    ///   `app_state.name_answered`; every phase with a target zone (k_arena: room_4) when the
    ///   ego's position lies in that zone (world/spawn_zone.hpp's mapZoneContains, footprint and z
    ///   span); k_jump on a grounded->airborne transition with vz >= 3000 mm/s; k_ski after
    ///   k_ski_ticks_to_advance skiing ticks; k_melee once every block of blocker group 0 is
    ///   destroyed, where an ego MeleeSwingEvent this tick that meleeReachesBlock (with the ego's
    ///   own suit_type) reports for a live block of that group marks it for removal by the next
    ///   beforeTick (swings of other agents and swings that do not reach leave it); k_fire once the
    ///   ego fired; k_shoot_box / k_disc / k_grenades once every block of blocker group 1 / 2 / 3
    ///   is destroyed; k_shielded on a DeployableDamageEvent on a block of group 2 while that phase
    ///   is active, or as soon as every block of group 2 is destroyed (so a group cleared early
    ///   never stalls the run; the next phase's entry effects -- grant and popup -- follow as on a
    ///   hit); k_boss on the boss's death; k_view_3d on any view other than k_side_2d; k_view_third
    ///   once every enabled port (app_state.third_ports_enabled) was shown (view k_third with
    ///   that third_port) on a tick since its entry (no enabled port: at once); k_view_first on
    ///   view k_first;
    ///   k_balcony, k_roof and k_leg_c in their target zones; k_leg_a, k_leg_b, k_leg_d and
    ///   k_leg_e (the technique rules) in their target zones with the technique latch set, where
    ///   each tick of such a row the latch becomes nextTechniqueLatch(latch,
    ///   techniqueUsed(rule, previous ego state, ego, events.damage, state.rubber_patches,
    ///   state.tick), the ego has been grounded outside the target zone for at least
    ///   k_technique_clear_ground_ticks consecutive ticks, counted from the last tick the
    ///   technique was used, reset on every spawn and phase entry); a tick grounded inside the
    ///   zone or airborne restarts that count; for k_in_zone_after_dash a tick
    ///   counts as used only with the ego's feet inside the pipe_hole zone, and grounding outside
    ///   the target never clears the latch; k_map (k_spawn_picked) once
    ///   notePick accepted a pick since its entry; k_pipe in its target zone
    ///   ("pipe_mouth"); k_armory (k_in_zone_after_dash) in "top_floor" with the dash latch set;
    ///   k_booths (k_booth_used) once a booth was applied since its entry; k_bots
    ///   (k_bots_destroyed) once every target bot died at least once since they spawned (any
    ///   DeathEvent with that victim, or the body gone); k_loadout (k_loadout_visited) on
    ///   app_state.loadout_screen_visited; k_tunnel and k_volcano in their target zones
    ///   ("tunnel_entrance", "volcano_bottom"; completing k_volcano makes the volcano bottom the
    ///   respawn anchor and pickable); k_grab (k_flag_grabbed) on an events.flags entry of kind
    ///   k_grabbed with agent 0 and flag_team k_core_team, or on state.flags holding a
    ///   k_core_team flag in FlagPhase::k_carried with holder 0, in any tick since its entry (the
    ///   entering tick excluded) -- so a flag grabbed before k_grab completes it on the first tick
    ///   after its entry; k_capture (k_flag_captured) on an events.flags entry of
    ///   kind k_captured with agent 0 since its entry (the entering tick's events excluded
    ///   likewise; any flag_team; a timed k_returned has agent 0 too and never counts). While
    ///   k_volcano, k_grab or k_capture is active (k_volcano is entered by reaching
    ///   "tunnel_entrance"), every beforeTick (after respawns and booths) swaps an ego arm that
    ///   cannot handle a flag to the default throw and clears such an arm entry from the stored
    ///   respawn tools (ensureFlagArm), so a booth or loadout pick with the railgun, the grapple
    ///   or an arm gun cannot block the grab and no respawn brings it back; the tutor line saying
    ///   so is queued at most once per phase. Never after completion. Entering k_done (after
    ///   k_capture) completes the course (view().completed). A carrier's death follows the game's
    ///   flag rules; the director does nothing special. Each tick the ego enters the
    ///   "booth_protector" zone (queued as a booth entry, any suit, applied or refused) while the
    ///   heavy bot is alive, the heavy's script gets a pending protector placement: it places its
    ///   own (CORE) protector turret at its next grounded rest at home: starting at once when the
    ///   heavy is resting (the turret appears when the arm's throw swing releases it, not on that
    ///   tick), else after the rest of its flight, at most about 650 ticks (6.5 s: climb, coast,
    ///   hover to empty, fall) plus any walk home. A pending request is dropped when the heavy dies
    ///   before placing (its respawn resets its script). Booths are live from k_booths on and once
    ///   completed; the light armour booth only while the ego's suit is not light. Each tick with
    ///   an ego body, every booth's presence becomes (booth live AND the ego's feet in its zone,
    ///   mapZoneContains); a booth whose presence is true now and was false on the previous tick
    ///   with an ego body (or which is the first tick after a director (re)spawn) is queued for the
    ///   next beforeTick, in booths() order. So re-entering queues it again, and a booth that
    ///   becomes live while the ego already stands in it counts as entered (the first k_booths tick
    ///   with the ego in a booth zone; the light armour booth on the tick after a suit change away
    ///   from light). Row hints: during a technique row, the first tick the ego is grounded inside
    ///   the target zone with the latch clear (after this tick's update) latches the row hint;
    ///   during k_leg_c, the first tick the ego is grounded inside the "bowl" zone with energy at
    ///   or below k_bowl_hint_energy_fraction of describe(its suit).energy latches it. While
    ///   latched, view().hint is the row's `hint` (placeholders left for the shell); it takes
    ///   precedence over the valley line and the "Stuck?" line and clears on phase entry. Without a
    ///   latched row hint, view().hint is the valley line ("You are in the valley...") during k_gap
    ///   once the valley hint was shown, else "Stuck? {respawn} restarts the section." in every
    ///   phase from k_gap on (k_gap included, k_done too), else empty. Completing a phase whose
    ///   target zone has a linked spawn zone (CourseMap::respawn_after) moves the respawn anchor
    ///   there and returns the respawn tools to the active row's unless a booth set them (the
    ///   respawn suit stays); when that row is `pickable`, the spawn zone also joins
    ///   pickableSpawnZones(). During k_gap, standing grounded inside the "valley" zone for
    ///   k_valley_stuck_ticks consecutive ticks shows the valley hint. Every phase entry queues
    ///   that phase's message as a tutor line, except a row whose rule is k_name_answered (k_name:
    ///   the name dialog asks for the name, so its message is only the panel's prompt and never
    ///   reaches the chat); entering the step after the k_name_answered row first queues "Nice to
    ///   meet you, <name>!" (name, or "friend" when empty). Popups: entering a row with
    ///   `Step::popup` raises that kind (k_disc k_shield, k_grenades k_grenades, k_map
    ///   k_map_screen, k_loadout k_loadout_screen, k_done k_complete); applying a booth (not
    ///   refused, beforeTick) raises boothPopup(booth) when set, then k_laser_aim when
    ///   boothRaisesLaserPopup(booth); raising a kind not raised before this run appends it to the
    ///   popup queue, raising it again does nothing; view().popup is the popup of the queue's front
    ///   (title and body key-substituted, free of `{`), nullopt when the queue is empty. The
    ///   k_map_screen popup is titled "MAP SCREEN" and its body is
    ///   ui::substituteKeyNames(step(Phase::k_map).message, key names); the k_loadout_screen popup
    ///   is titled "LOADOUT SCREEN" and its body is
    ///   ui::substituteKeyNames(step(Phase::k_loadout).message, key names).
    ///   The k_boom_blaster body names extension<weapon::Shockwave>(k_boom_blaster)->range in
    ///   whole metres, rounded down. The k_laser_aim title is "TARGETING LASER" and its body
    ///   contains the substituted marker_laser key name. Entering k_done raises
    ///   ui::TutorialPopupKind::k_complete (its Step::popup) in the same afterTick that sets
    ///   view().completed; its title is "TUTORIAL COMPLETE" and its body names free play, roaming
    ///   on and quitting, with key names substituted like the other popups. When an earlier popup
    ///   is still queued, view().popup stays that popup and k_complete shows after it, while
    ///   view().completed is already set.
    /// \pre Exactly once per tick, after that tick's beforeTick.
    void afterTick(GameServer const& server, WorldStepEvents const& events);

    /// \brief A spawn pick from the map screen, handed over by the physics thread between ticks.
    /// \detail Ignored unless (x_mm, y_mm) lies inside (boundary included) the footprint of a
    ///   spawn zone in pickableSpawnZones(). When several hold it, the one with the lowest
    ///   spawn-zone index wins. Accepted: that spawn zone becomes the respawn anchor
    ///   and `loadout.suit` the respawn suit; a k_spawn_picked step completes on the next
    ///   afterTick. While the Unlock::k_loadout_screen unlock is not in force (unlocksAt(active
    ///   phase), not completed), the respawn tools become the row after the phase whose
    ///   completion unlocked that zone (its weapons and spawn_slot), and a later phase completion
    ///   that moves the anchor returns them to the active row's (the suit stays). Once it is in
    ///   force (or completed), the respawn tools become `loadout.weapons` with slot
    ///   defaultSpawnSlot(loadout.weapons), kept on later anchor moves. Nothing moves now: the
    ///   next director respawn (death or K) uses them, until the next booth, accepted pick or
    ///   loadout pick (beforeTick).
    /// \pre Between ticks; validateLoadout(loadout).
    void notePick(double x_mm, double y_mm, Loadout const& loadout);

    /// \brief The spawn zones pickable on the map screen, ascending: each completed row with
    ///   `pickable` adds its respawn_after spawn zone. Empty until k_roof completes.
    [[nodiscard]] std::span<std::size_t const> pickableSpawnZones() const {
        return m_pickable_spawn_zones;
    }

    /// \brief The checklist/prompt/gates/marker/popup for the shell, as of the last afterTick
    ///   (or the initial k_name view before any tick). See ui::TutorialView for the contract.
    /// \detail `show_flags` is true exactly while the active phase is k_grab or later (the
    ///   k_flags unlock), or once completed. `glows` holds one disc, the crater glow (the
    ///   "crater_glow" zone, ui::TutorialView::glows), in every view from the initial one on, at
    ///   every phase and once completed. `completed` turns true on entering k_done (after
    ///   k_capture); the shell's completion write (TutorialShell::update's `write_completion`,
    ///   tutorial/shell_state.hpp) then sets `tutorial_completed = true`.
    [[nodiscard]] ui::TutorialView const& view() const { return m_view; }
    /// \brief The active phase.
    [[nodiscard]] Phase phase() const { return m_phase; }
    /// \brief The ids addDeployable returned for blocker group `group`, in blockerSet order
    ///   (empty before the first beforeTick).
    /// \pre group < k_blocker_group_count.
    [[nodiscard]] std::span<std::uint64_t const> blockerIds(std::size_t group) const {
        return m_blocker_ids[group];
    }

    /// \brief Drains the chat lines the tutor wants posted since the last call, oldest first,
    ///   already substituted (no `{placeholder}` left). Empty when nothing happened. The caller
    ///   posts them as k_tutor_agent_id, scope k_all, in order.
    [[nodiscard]] std::vector<std::string> takeTutorLines();

    /// \brief The roster tags the session publishes beside the ego's own, in this order: the
    ///   tutor {k_tutor_agent_id, "unbound-tutor", body and effect Color{200,200,200,255}} and the
    ///   boss {k_boss_agent_id, std::string(k_boss_name), body Color{200,40,40,255}, effect
    ///   Color{255,90,60,255}}, then the six target bots in k_scripted_agents order with their
    ///   roster names and the boss's colours; uid 0 for all. The same for every call over the run.
    /// \detail The tutor's grey is an engineering choice: it never has a body, so its tag exists
    ///   only to name its chat lines. The boss is a real playing agent whose score row comes from
    ///   the server's stats; its tag gives it name and colours.
    [[nodiscard]] std::vector<AgentIdentity> rosterIdentities() const;

   private:
    /// \brief Removes block `index` of blocker group `group` from the server and marks it
    ///   destroyed; does nothing for a block already destroyed.
    void removeBlock(GameServer& server, std::size_t group, std::size_t index);
    /// \brief Applies the active step's pending entry effect (step(m_phase).entry, see
    ///   EntryEffect): k_grant_weapons sets the ego's weapons to the row's weapons with its
    ///   spawn_slot; k_spawn_boss spawns the boss at the boss spawn zone's anchor and resets its
    ///   script; k_open_group removes every live block of the row's blocker group; k_none does
    ///   nothing.
    void applyPhaseEntry(GameServer& server);
    /// \brief The ego body to (re)spawn: the current respawn anchor's footprint anchor through
    ///   makeSpawnState with `loadout` and `spawn_hold`.
    [[nodiscard]] PlayerState spawnBodyAtAnchor(Loadout const& loadout,
                                                NanosecondI64 spawn_hold) const;
    /// \brief The tools a (re)spawn hands the ego.
    struct RespawnTools {
        /// Loadout form: the k_arm entry is the arm weapon (k_none for the default throw).
        std::array<weapon::WeaponType, k_inventory_slot_count> weapons{};
        std::uint8_t spawn_slot = 0;
        /// Kept when a phase completion moves the anchor (a booth's tools); false for a pick's.
        bool keep_on_anchor_move = false;
    };

    /// \brief resetAgent(0, spawn), then setAgentWeapons(0, respawnTools().weapons,
    ///   respawnTools().spawn_slot) and setAgentArm(0, respawnTools().weapons[k_arm]) (a full
    ///   pouch); clears the technique latch and the booth presence, so a booth under the fresh
    ///   body counts as entered on the next afterTick. Increments the respawn generation and sets
    ///   the respawn yaw: atan2 from the respawn spawn zone's footprint anchor toward the
    ///   footprint AABB centre of CourseMap::face_zone[active phase], nullopt when there is none,
    ///   the course is completed, or the centre lies within k_respawn_face_min_mm of the anchor.
    void spawnEgo(GameServer& server, PlayerState const& spawn);

    /// \brief While k_volcano, k_grab or k_capture is active (not completed): when the stored
    ///   respawn tools hold an arm entry whose arm item cannot handle a flag, that entry becomes
    ///   k_none, so no later respawn brings it back; and when the ego has a body whose arm cannot
    ///   handle a flag (game::armCanHandleFlag false): when its current slot is the arm slot,
    ///   setAgentWeapons(0, its weapons, defaultSpawnSlot(them)) first; then setAgentArm(0,
    ///   k_none) (the default throw). On the first successful swap of the phase the flag-arm tutor
    ///   line is queued. Otherwise nothing.
    void ensureFlagArm(GameServer& server);
    /// \brief The weapons and spawn_slot the next (re)spawn uses: the stored tools (an accepted
    ///   pick's row, or the last booth's result), else the active row's.
    [[nodiscard]] RespawnTools respawnTools() const;
    /// \brief Whether booth `booth_index` is live for an ego wearing `suit` (see afterTick).
    /// \pre booth_index < booths().size().
    [[nodiscard]] bool boothLive(std::size_t booth_index, suit::SuitType suit) const;
    /// \brief Whether the loadout gate is open: completed, or unlocksAt(active phase) holds
    ///   Unlock::k_loadout_screen.
    [[nodiscard]] bool loadoutGateOpen() const;
    /// \brief Appends `kind` to the popup queue unless it was raised before this run.
    void raisePopup(ui::TutorialPopupKind kind);
    /// \brief Applies the queued booths (see beforeTick).
    void applyBooths(GameServer& server);
    /// \brief Recomputes m_view from the phase, counters and map (see ui::TutorialView).
    void rebuildView();
    /// \brief Whether the active phase's completion rule (afterTick's \detail) holds for `ego`
    ///   (nullopt = no body) and the latched counters.
    [[nodiscard]] bool phaseComplete(std::optional<PlayerState> const& ego) const;
    /// \brief mapZoneContains of map zone `zone_index` at the ego's position.
    [[nodiscard]] bool egoInZone(PlayerState const& ego, std::size_t zone_index) const;
    /// \brief True when blocker group `group` has blocks and every one was destroyed.
    [[nodiscard]] bool blockerGroupCleared(std::size_t group) const;
    /// \brief Moves to the next phase: clears per-phase latches, moves the respawn anchor to the
    ///   completed phase's respawn_after when set, queues the entry lines, arms the entry effect
    ///   when the new row has one; entering k_done marks the course completed.
    void advancePhase();
    /// \brief Queues `phase`'s message (keys substituted); entering the step after the
    ///   k_name_answered row first queues "Nice to meet you, <name>!" (name, or "friend" when
    ///   empty).
    void queueEntryLines(Phase phase);

    double m_respawn_delay_s;
    GameMap const* m_map;
    CourseMap m_course;
    std::size_t m_respawn_spawn_zone = 0;
    /// \brief The suit every director (re)spawn of the ego wears; light until a pick.
    suit::SuitType m_respawn_suit = suit::SuitType::k_light;
    /// \brief The tools respawns use after a pick or a booth; nullopt = the active row's.
    std::optional<RespawnTools> m_respawn_tools;
    /// \brief Per booths() entry: the ego's feet were in its zone on the last tick it was live.
    std::vector<bool> m_booth_inside;
    /// \brief Indices into booths() entered since the last beforeTick, in entry order.
    std::vector<std::size_t> m_booth_queue;
    /// \brief A booth was applied since the active step's entry.
    bool m_booth_used = false;
    /// \brief An ego k_grabbed FlagEvent on a k_core_team flag was seen since the active step's
    ///   entry.
    bool m_flag_grabbed = false;
    /// \brief An ego k_captured FlagEvent was seen since the active step's entry.
    bool m_flag_captured = false;
    /// \brief The flag-arm tutor line was queued during the active step.
    bool m_flag_arm_line_shown = false;
    /// \brief Per TutorialPopupKind: raised at some point this run.
    std::array<bool, ui::k_tutorial_popup_kind_count> m_popup_raised{};
    /// \brief Raised popup kinds not yet reported dismissed, in raise order.
    std::vector<ui::TutorialPopupKind> m_popup_queue;
    /// \brief pickableSpawnZones(), ascending, unique.
    std::vector<std::size_t> m_pickable_spawn_zones;
    /// \brief Per entry of m_pickable_spawn_zones: the phase whose completion unlocked it.
    std::vector<Phase> m_pickable_unlocked_by;
    /// \brief The server's zone owners must be (re)sent by the next beforeTick.
    bool m_owners_dirty = true;
    /// \brief notePick accepted a pick since the active step's entry.
    bool m_spawn_picked = false;
    /// \brief app_state.loadout_picks as of the last beforeTick.
    std::uint32_t m_loadout_picks_seen = 0;

    bool m_started = false;
    Phase m_phase = Phase::k_name;
    bool m_pending_phase_entry = false;
    bool m_completed = false;

    std::array<std::vector<std::uint64_t>, k_blocker_group_count> m_blocker_ids;
    std::array<std::vector<bool>, k_blocker_group_count> m_blocker_destroyed;

    bool m_ego_dead = false;
    std::int64_t m_respawn_ticks_remaining = 0;

    std::optional<PlayerState> m_prev_ego;
    TutorialAppState m_last_app_state;
    std::vector<std::string> m_tutor_lines;

    bool m_jumped = false;
    std::int32_t m_ski_ticks = 0;
    std::int32_t m_valley_grounded_ticks = 0;
    bool m_valley_hint_shown = false;
    bool m_fired = false;
    /// \brief Set by a DeployableDamageEvent on a block of the active step's blocker group while
    ///   that step's rule is k_group_hit_or_cleared, cleared on every phase entry.
    bool m_group_hit_this_phase = false;
    /// \brief (group, index) of blocks an ego melee swing reached during a k_group_meleed step;
    ///   the next beforeTick removes them.
    std::vector<std::pair<std::size_t, std::size_t>> m_melee_removals;
    bool m_boss_spawned = false;
    bool m_boss_dead = false;
    BossScript m_boss_script;

    /// \brief The number of target bots: k_scripted_agents after the boss.
    static constexpr std::size_t k_bot_count = k_scripted_agents.size() - 1;
    /// \brief One target bot's director-side record.
    struct BotRecord {
        Vec3Point<ExactLength> anchor;
        bool alive = false;
        std::int64_t respawn_ticks_remaining = 0;
        bool destroyed_once = false;
    };
    /// \brief Spawns target bot `bot` (index into the bots of k_scripted_agents) at its anchor
    ///   with the tutorial spawn hold and resets its script part.
    void spawnBot(GameServer& server, std::size_t bot);
    /// \brief Spawns every target bot (EntryEffect::k_spawn_bots).
    void spawnBots(GameServer& server);
    /// \brief Counts down dead bots' respawns and feeds the live ones their scripted inputs.
    void driveBots(GameServer& server);
    bool m_bots_spawned = false;
    std::array<BotRecord, k_bot_count> m_bots{};
    Vec3Point<ExactLength> m_ring_centre;
    HoverScript m_hover_script;
    PairScript m_pair_script;
    RingScript m_ring_script = makeRingScript();

    /// \brief The technique latch of the active technique row (see CompletionRule), false on
    ///   every phase entry.
    bool m_technique_latch = false;
    /// \brief Consecutive ticks of the active technique row the ego stood grounded outside the
    ///   target zone without using the technique, 0 on every spawn and phase entry.
    std::int32_t m_grounded_outside_ticks = 0;
    /// \brief Set once the active row's hint condition was met (see afterTick), false on every
    ///   phase entry.
    bool m_row_hint_shown = false;
    /// Director (re)spawns of the ego so far (TutorialView::respawn_generation).
    std::uint32_t m_respawn_generation = 0;
    /// The latest respawn's heading (TutorialView::respawn_yaw_rad).
    std::optional<double> m_respawn_yaw;
    /// Bit p-1 set: third-person port p was on screen on some tick since the phase's entry.
    std::uint8_t m_third_ports_seen = 0;

    ui::TutorialView m_view;
};

}  // namespace unbound::tutorial
