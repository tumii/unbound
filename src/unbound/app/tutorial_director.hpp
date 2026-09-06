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

// The tutorial course's phase machine (PLAN-tutorial-map, PLAN-improve-first-half-of-tutorial),
// run by the local physics thread between ticks -- the only place the course's own scripted
// world changes (spawns, weapon grants, respawns, the boss, the tutor's chat lines) enter the
// simulation. See physics/tutorial_course.hpp for the course's coordinates and
// app/tutorial_boss.hpp for the boss's own script.
namespace unbound::app {

/// \brief The tutorial's phase machine, run by the local physics thread between ticks.
/// \detail Owns the phase, the completion counters (blocks destroyed, damage to shielded blocks,
///   ski ticks, valley ticks, respawn countdown), the boss script state, the deployable ids it
///   placed and the queue of chat lines the tutor wants posted. Deterministic given the server's
///   state and the inputs it is shown; reads no clock, no config, no devices.
class TutorialDirector final : public TutorialDirectorInterface {
   public:
    /// \pre `map` outlives the director; `respawn_delay_s >= 0`.
    TutorialDirector(GameMap const* map, double respawn_delay_s);

    /// \brief Runs BEFORE `server.tick()`: first call assigns the tutor to the spectator sentinel,
    ///   spawns the ego (assignTeam 0 + resetAgent at the k_name section) and the five course
    ///   deployables, and queues the k_name phase's own message; every call applies a pending
    ///   weapon grant, respawns a dead ego once the delay has elapsed, spawns the boss on the
    ///   k_boss entry, and feeds the boss its scripted input.
    /// \pre Called between ticks (GameServer::setConstraint's discipline), exactly once per
    ///   tick, before afterTick for that tick.
    void beforeTick(GameServer& server, TutorialAppState const& app_state) override;

    /// \brief Runs AFTER `server.tick()`: evaluates the active phase's completion rule (phase
    ///   table) against `server.state()` (this tick's and the previous tick's ego state, for
    ///   the grounded-transition rules), `events` and the `app_state` given to the preceding
    ///   beforeTick, advances at most one phase per tick (queuing that phase's chat lines), and
    ///   refreshes view().
    /// \pre Exactly once per tick, after that tick's beforeTick.
    void afterTick(GameServer const& server, WorldStepEvents const& events) override;

    /// \brief The checklist/prompt/gates for the shell, as of the last afterTick (or the initial
    ///   k_name view before any tick).
    [[nodiscard]] ui::TutorialView const& view() const override { return m_view; }
    /// \brief See TutorialDirectorInterface::bossName.
    [[nodiscard]] std::string_view bossName() const override { return tutorial::k_boss_name; }
    [[nodiscard]] tutorial::Phase phase() const { return m_phase; }
    /// \brief The ids addDeployable returned, in courseDeployables() order (empty before the
    ///   first beforeTick).
    [[nodiscard]] std::span<std::uint64_t const> deployableIds() const { return m_deployable_ids; }

    [[nodiscard]] std::vector<std::string> takeTutorLines() override;

   private:
    void applyPhaseEntry(GameServer& server);
    void rebuildView();
    [[nodiscard]] bool phaseComplete(std::optional<PlayerState> const& ego) const;
    void advancePhase();
    void queueEntryLines(tutorial::Phase phase);

    // Retained for API stability (constructor \pre says it outlives the director) even though
    // every spawn now goes through makeSpawnStateOnSurface (no map lookup) -- the boss/roof
    // spawnSurfaceHeight bug this plan fixes is exactly why.
    [[maybe_unused]] GameMap const* m_map;
    double m_respawn_delay_s;

    bool m_started = false;
    tutorial::Phase m_phase = tutorial::Phase::k_name;
    bool m_pending_phase_entry = false;
    bool m_completed = false;

    std::vector<std::uint64_t> m_deployable_ids;

    bool m_ego_dead = false;
    std::int64_t m_respawn_ticks_remaining = 0;

    std::optional<PlayerState> m_prev_ego;
    TutorialAppState m_last_app_state;
    std::vector<std::string> m_tutor_lines;

    bool m_seen_move_left = false;
    bool m_seen_move_right = false;
    bool m_jumped = false;
    std::int32_t m_ski_ticks = 0;
    std::int32_t m_valley_grounded_ticks = 0;
    bool m_valley_hint_shown = false;
    bool m_fired = false;
    std::array<bool, 3> m_block_destroyed{};
    /// \brief Set once a DeployableDamageEvent lands on the first shielded block (index 0 of
    ///   m_shielded_destroyed/tutorial::k_shielded_block_x_mm) -- k_shielded's own completion
    ///   rule (PLAN-tutorial-playtest-findings finding 4).
    bool m_pistol_hit_landed = false;
    std::array<bool, 2> m_shielded_destroyed{};
    bool m_boss_spawned = false;
    bool m_boss_dead = false;
    BossScript m_boss_script;

    /// \brief The zone (physics/tutorial_course.hpp's zoneStartPhase) currently shown by
    ///   rebuildView's `tasks` -- lags `phase()`'s own zone until the ego's x reaches that zone's
    ///   sectionSpawnXmm (PLAN-tutorial-playtest-findings finding 2).
    tutorial::Phase m_displayed_zone_start = tutorial::Phase::k_name;

    ui::TutorialView m_view;
};

}  // namespace unbound::app
