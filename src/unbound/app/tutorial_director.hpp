#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/app/tutorial_boss.hpp"
#include "src/unbound/app/tutorial_channels.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/tutorial_course.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "src/unbound/world/map_data.hpp"

// The tutorial course's phase machine (PLAN-tutorial-course-zones), run by the local physics
// thread between ticks -- the only place the course's own scripted world changes (spawns, weapon
// grants, respawns, the blocks, the boss, the tutor's chat lines) enter the simulation. Every
// place it reacts to is a named course zone in the map (physics/tutorial_course.hpp's
// resolveCourseMap); app/tutorial_boss.hpp holds the boss's own script.
namespace unbound::app {

/// \brief The tutorial's phase machine, run by the local physics thread between ticks.
/// \detail Owns the phase, the completion counters, the respawn anchor, the boss script state,
///   the blocker ids it placed and the queue of chat lines the tutor wants posted. Deterministic
///   given the server's state, the map and the inputs it is shown; reads no clock, no config, no
///   devices.
class TutorialDirector final : public TutorialDirectorInterface {
   public:
    /// \brief A director at k_name that has placed nothing yet: resolves the course from `*map`
    ///   (tutorial::resolveCourseMap), sets the respawn anchor to the start spawn zone and builds
    ///   the initial k_name view (view() is valid before any tick).
    /// \pre respawn_delay_s >= 0; map != nullptr, outlives the director, and
    ///   tutorial::resolveCourseMap(*map).problems is empty.
    TutorialDirector(double respawn_delay_s, GameMap const* map);

    /// \brief Runs BEFORE `server.tick()`.
    /// \detail First call: the tutor becomes a spectator, the ego is spawned (team 0) at the
    ///   start anchor (the first spawn zone linked to "start", through makeSpawnState, so the
    ///   spawn zone's z span applies), every blocker group's blockerDeployables (inside that
    ///   zone's footprint AABB and z span) is added with GameServer::addDeployable, and the k_name
    ///   line is queued. Every call: applies a pending phase-entry effect (k_fire grants the
    ///   pistol, k_disc the disc launcher in slot 2, k_boss spawns the boss at the anchor of the
    ///   spawn zone linked to "boss"), respawns a dead ego at the current respawn anchor once the
    ///   delay has elapsed, and feeds a live boss its scripted input aimed at the ego.
    /// \pre Called between ticks (GameServer::setConstraint's discipline), exactly once per
    ///   tick, before afterTick for that tick.
    void beforeTick(GameServer& server, TutorialAppState const& app_state) override;

    /// \brief Runs AFTER `server.tick()`: evaluates the active phase's completion rule against
    ///   `server.state()` and `events`, advances at most one phase per tick (queuing that phase's
    ///   chat lines), and refreshes view().
    /// \detail Completion rules: k_name on `app_state.name_answered`; every phase with a
    ///   target zone when the ego's position lies in that zone (world/spawn_zone.hpp's
    ///   mapZoneContains, footprint and z span), plus k_p_dash needing a dash this phase,
    ///   k_p_grind a wall ride this phase and k_p_speed a speed >= tutorial::k_speed_gate_min_mm_s;
    ///   k_jump on a grounded->airborne transition with vz >= 3000 mm/s; k_ski after
    ///   tutorial::k_ski_ticks_to_advance skiing ticks; k_fire once the ego fired; k_blocks /
    ///   k_disc / k_grenades once every block of blocker group 0 / 1 / 2 is destroyed; k_shielded /
    ///   k_mixed on a DeployableDamageEvent on a block of group 1 / 2 while that phase is active,
    ///   or as soon as every block of group 1 / 2 is destroyed (so a group cleared early never
    ///   stalls the run; the next phase's entry effects -- grant and popup -- follow as on a hit);
    ///   k_boss on the boss's death; the view phases on app_state.view; k_keys on
    ///   app_state.keys_configured; k_p_exit completes the course (k_done, view().completed).
    ///   Completing a phase whose target zone has a linked spawn zone
    ///   (CourseMap::respawn_after) moves the respawn anchor there. During k_gap, standing
    ///   grounded inside the "valley" zone for tutorial::k_valley_stuck_ticks consecutive ticks
    ///   shows the valley hint.
    ///   Every phase entry queues that phase's message as a tutor line; entering k_move_left
    ///   first queues a greeting naming the player (app_state.player_name, or "friend" when
    ///   empty).
    /// \pre Exactly once per tick, after that tick's beforeTick.
    void afterTick(GameServer const& server, WorldStepEvents const& events) override;

    /// \brief The checklist/prompt/gates/marker/popup for the shell, as of the last afterTick
    ///   (or the initial k_name view before any tick). See ui::TutorialView for the contract.
    [[nodiscard]] ui::TutorialView const& view() const override { return m_view; }
    /// \brief See TutorialDirectorInterface::bossName.
    [[nodiscard]] std::string_view bossName() const override { return tutorial::k_boss_name; }
    /// \brief The active phase.
    [[nodiscard]] tutorial::Phase phase() const { return m_phase; }
    /// \brief The ids addDeployable returned for blocker group `group`, in blockerSet order
    ///   (empty before the first beforeTick).
    /// \pre group < tutorial::k_blocker_group_count.
    [[nodiscard]] std::span<std::uint64_t const> blockerIds(std::size_t group) const {
        return m_blocker_ids[group];
    }

    [[nodiscard]] std::vector<std::string> takeTutorLines() override;
    [[nodiscard]] std::optional<std::uint8_t> takeFreshEgoSlot() override;

   private:
    /// \brief Applies the active phase's pending entry effect: k_fire / k_disc set the ego's
    ///   weapons to weaponsForPhase with spawnSlotForPhase; k_boss spawns the boss at the boss
    ///   spawn zone's anchor and resets its script. Other phases: nothing.
    void applyPhaseEntry(GameServer& server);
    /// \brief The ego body to (re)spawn: the current respawn anchor's footprint anchor through
    ///   makeSpawnState with `loadout` and `spawn_hold`.
    [[nodiscard]] PlayerState spawnBodyAtAnchor(Loadout const& loadout,
                                                NanosecondI64 spawn_hold) const;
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
    ///   (k_fire, k_disc, k_boss); k_p_exit goes to k_done and marks the course completed.
    void advancePhase();
    /// \brief Queues `phase`'s message (keys substituted), preceded on k_move_left by the
    ///   greeting naming the player ("friend" when no name).
    void queueEntryLines(tutorial::Phase phase);

    double m_respawn_delay_s;
    GameMap const* m_map;
    tutorial::CourseMap m_course;
    std::size_t m_respawn_spawn_zone = 0;

    bool m_started = false;
    tutorial::Phase m_phase = tutorial::Phase::k_name;
    bool m_pending_phase_entry = false;
    bool m_completed = false;

    std::array<std::vector<std::uint64_t>, tutorial::k_blocker_group_count> m_blocker_ids;
    std::array<std::vector<bool>, tutorial::k_blocker_group_count> m_blocker_destroyed;

    bool m_ego_dead = false;
    std::int64_t m_respawn_ticks_remaining = 0;

    std::optional<PlayerState> m_prev_ego;
    TutorialAppState m_last_app_state;
    std::vector<std::string> m_tutor_lines;
    /// \brief See takeFreshEgoSlot: the current_slot of a fresh ego body beforeTick just wrote via
    ///   resetAgent, until takeFreshEgoSlot drains it.
    std::optional<std::uint8_t> m_fresh_ego_slot;

    bool m_jumped = false;
    std::int32_t m_ski_ticks = 0;
    std::int32_t m_valley_grounded_ticks = 0;
    bool m_valley_hint_shown = false;
    bool m_fired = false;
    /// \brief Set by a DeployableDamageEvent on a blocker-group-1 block while k_shielded is
    ///   active (the phase guard excludes a stray earlier hit).
    bool m_shielded_hit_landed = false;
    /// \brief Set by a DeployableDamageEvent on a blocker-group-2 block while k_mixed is active.
    bool m_mixed_hit_landed = false;
    bool m_boss_spawned = false;
    bool m_boss_dead = false;
    BossScript m_boss_script;

    /// \brief Set whenever `dashFlashActive(*ego, tick)` while k_p_dash is active, cleared on every
    ///   phase entry.
    bool m_dashed_this_phase = false;
    /// \brief Set whenever `ego->structure_supported` while k_p_grind is active, cleared on every
    ///   phase entry.
    bool m_wall_ridden_this_phase = false;

    ui::TutorialView m_view;
};

}  // namespace unbound::app
