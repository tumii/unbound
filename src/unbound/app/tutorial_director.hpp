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
    /// \pre `respawn_delay_s >= 0`; `map != nullptr` and `*map` outlives the director (reverts
    ///   the 2026-09-06 hygiene removal -- the parcours stations' own spawn/respawn need
    ///   `spawnSurfaceHeight` again, physics/tutorial_course.hpp's `sectionSpawnUsesMapSurface`).
    TutorialDirector(double respawn_delay_s, GameMap const* map);

    /// \brief Runs BEFORE `server.tick()`: first call assigns the tutor to the spectator sentinel
    ///   and spawns the ego (assignTeam 0 + resetAgent at the k_name section) and the five course
    ///   deployables; the k_name phase's own message is queued on the first call (this one or a
    ///   later one) whose `app_state.key_names.chat` is non-empty, exactly once; every call
    ///   applies a pending weapon grant, respawns a dead ego once the delay has elapsed, spawns
    ///   the boss on the k_boss entry, and feeds the boss its scripted input.
    /// \detail The k_name message is deferred rather than always queued on the very first call
    ///   because main's shell may not yet have published a `TutorialAppState` with real key names
    ///   at that point (a startup ordering race) -- queuing straight off `app_state.key_names`
    ///   then would substitute every placeholder as "(unbound)" once.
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
    [[nodiscard]] std::optional<std::uint8_t> takeFreshEgoSlot() override;

   private:
    void applyPhaseEntry(GameServer& server);
    /// \brief The ego body to (re)spawn for the CURRENT phase (`m_phase`): `sectionSpawn(m_phase)`
    ///   resolved to a concrete `PlayerState` with `loadout` and `spawn_hold`, either directly (a
    ///   2D phase's own explicit `z_mm`, via `makeSpawnStateOnSurface`) or through `*m_map`'s own
    ///   surface at that (x, y) (every parcours phase, via `makeSpawnState`) -- see
    ///   `tutorial::sectionSpawnUsesMapSurface`.
    /// \pre `m_map != nullptr` (the constructor's own precondition) when
    ///   `tutorial::sectionSpawnUsesMapSurface(m_phase)` is true.
    [[nodiscard]] PlayerState spawnBodyForPhase(Loadout const& loadout,
                                                NanosecondI64 spawn_hold) const;
    void rebuildView();
    [[nodiscard]] bool phaseComplete(std::optional<PlayerState> const& ego) const;
    void advancePhase();
    void queueEntryLines(tutorial::Phase phase);

    double m_respawn_delay_s;
    GameMap const* m_map;

    bool m_started = false;
    /// \brief Set once the k_name phase's own message has been queued (beforeTick's own doc) --
    ///   guards against queuing it more than once while waiting for a non-empty
    ///   `app_state.key_names.chat`.
    bool m_name_message_queued = false;
    tutorial::Phase m_phase = tutorial::Phase::k_name;
    bool m_pending_phase_entry = false;
    bool m_completed = false;

    std::vector<std::uint64_t> m_deployable_ids;

    bool m_ego_dead = false;
    std::int64_t m_respawn_ticks_remaining = 0;

    std::optional<PlayerState> m_prev_ego;
    TutorialAppState m_last_app_state;
    std::vector<std::string> m_tutor_lines;
    /// \brief See takeFreshEgoSlot: the current_slot of a fresh ego body beforeTick just wrote via
    ///   resetAgent, until takeFreshEgoSlot drains it.
    std::optional<std::uint8_t> m_fresh_ego_slot;

    bool m_seen_move_left = false;
    bool m_seen_move_right = false;
    bool m_jumped = false;
    std::int32_t m_ski_ticks = 0;
    std::int32_t m_valley_grounded_ticks = 0;
    bool m_valley_hint_shown = false;
    bool m_fired = false;
    std::array<bool, 3> m_block_destroyed{};
    /// \brief Set once a DeployableDamageEvent lands on the first shielded block (index 0 of
    ///   m_shielded_destroyed/tutorial::k_shielded_block_x_mm) WHILE `m_phase == k_shielded` --
    ///   k_shielded's own completion rule (PLAN-tutorial-playtest-findings finding 4). The phase
    ///   check excludes a ball still in flight from the earlier k_blocks phase that happens to
    ///   land on the first shielded block after k_shielded's own entry (unlikely geometry, but
    ///   real: k_blocks' ball launcher can reach that far).
    bool m_pistol_hit_landed = false;
    std::array<bool, 2> m_shielded_destroyed{};
    bool m_boss_spawned = false;
    bool m_boss_dead = false;
    BossScript m_boss_script;

    /// \brief Set whenever `ego->dash_flash_ticks > 0` while `m_phase == k_p_dash`, cleared on
    ///   every phase entry (PLAN-tutorial-3d-parcours) -- k_p_dash's own completion rule needs a
    ///   dash performed DURING this phase, not merely a stale flash from a dash back in the 2D
    ///   course.
    bool m_dashed_this_phase = false;
    /// \brief Set whenever `ego->structure_supported` while `m_phase == k_p_grind`, cleared on
    ///   every phase entry -- k_p_grind's own completion rule, the wall-ride analogue of
    ///   `m_dashed_this_phase`.
    bool m_wall_ridden_this_phase = false;

    /// \brief The zone (physics/tutorial_course.hpp's zoneStartPhase) currently shown by
    ///   rebuildView's `tasks` -- lags `phase()`'s own zone until the ego comes within
    ///   `tutorial::k_zone_arrival_radius_mm` of that zone's own `sectionSpawn`
    ///   (PLAN-tutorial-playtest-findings finding 2, PLAN-tutorial-3d-parcours's radius rule).
    tutorial::Phase m_displayed_zone_start = tutorial::Phase::k_name;

    ui::TutorialView m_view;
};

}  // namespace unbound::app
