/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"

// The match a server runs, as pure data.
namespace unbound {

/// \brief The match a server runs: mode rules, phase clock, scores, teams, ladder and the live
///   zone owners. Stepped only by rules/match.hpp; never part of WorldState or a snapshot (the
///   wire carries its projection, MatchStateData).
/// \detail Default-constructed it is the match a fresh server starts with: k_roam rules, phase
///   live, no teams, empty ladder, no zone owners. Time in the current phase is derived, never
///   stored: `(now - phase_start_tick)` in physics ticks, `now` being the world's tick the match
///   was last stepped or acted on at; likewise time in the round from `round_start_tick` and time
///   in sudden death from `overtime_start_tick`.
struct MatchState {
    ModeRules rules = rulesFor(ModeKind::k_roam);
    MatchPhase phase = MatchPhase::k_live;
    TickPoint phase_start_tick = tickFromNanos(0);  ///< the tick the current phase began
    TickPoint round_start_tick = tickFromNanos(0);  ///< the tick the current round went live
    std::uint32_t round_index = 0;
    std::array<std::int64_t, k_max_teams + 1> team_scores{};  ///< index = team id; 0 = FFA bucket
    std::map<std::uint64_t, std::int64_t>
        agent_kills;  ///< teamless k_kills only: agent id -> points banked this phase (kills times
                      ///< their flag multiplier plus flag hold points, stepMatch); empty in every
                      ///< other mode
    /// Teamless k_kills with flag_hold_score > 0 only: agent id -> physics ticks it carried a
    /// flag since its last hold point, always below one second's ticks. Cleared with agent_kills.
    std::map<std::uint64_t, std::uint32_t> flag_hold_ticks;
    OvertimeKind overtime = OvertimeKind::k_none;
    bool sudden_death_spent = false;  ///< a sudden death already ran in this live phase
    TickPoint overtime_start_tick = tickFromNanos(0);  ///< the tick the current sudden death began
    std::map<std::uint64_t, std::uint8_t> teams;  ///< agent id -> team (k_spectator_team incl.)
    std::size_t auto_join_parity = 0;             ///< chooseAutoTeam's full-tie cursor
    std::vector<std::uint64_t> queue;             ///< the ladder, front first (humans only)
    std::vector<std::uint64_t> eliminated;        ///< out of the current round
    bool match_over = false;  ///< the current intermission ends the match, not the round
    /// The agent that won the match the current intermission ends, kept at the ladder's front when
    /// it rotates; nullopt when nobody won (a draw, an abandoned match, no match decided yet).
    /// Agent 0 (k_ego_agent_id) is a valid winner.
    std::optional<std::uint64_t> match_winner;
    TickPoint map_start_tick = tickFromNanos(0);        ///< the tick the current map began
    std::uint32_t matches_played = 0;                   ///< matches (duel sets) finished this map
    std::map<std::uint64_t, std::uint32_t> match_wins;  ///< agent id -> matches won this map
    bool map_over = false;                              ///< the current intermission ends the map
    /// The agent that won the map just ended; nullopt when nobody did. Agent 0 is a valid winner.
    std::optional<std::uint64_t> map_winner;
    bool map_deciding = false;                   ///< mapVerdict asked to play the current set out
    std::vector<std::uint8_t> zone_owners;       ///< one per map zone, map order
    bool slice_wars_active = false;              ///< k_slice_wars on a valid layout
    std::vector<MatchEventData> pending_events;  ///< announced by the next stepMatch
    std::vector<std::uint64_t>
        ready;                  ///< ladder entrants that declared ready this warmup, in order
    bool ready_forced = false;  ///< `/force ready` ran this warmup
    std::uint8_t countdown_left =
        0;  ///< seconds the ready countdown has left to announce; 0 = none running
    TickPoint countdown_start_tick = tickFromNanos(0);  ///< the tick the ready countdown began
    /// k_shootout: this match's random draw (rules/shootout.hpp shootoutDraw at go-live), the
    /// last tie-break of every later line; empty outside a shootout match.
    std::vector<std::uint64_t> shootout_draw;
    /// k_shootout: this round's line, both teams interleaved, front first (a team's part is
    /// shootoutLine); empty outside a shootout round.
    std::vector<std::uint64_t> shootout_line;
    /// k_shootout: per team id, the agent fighting for it now; nullopt when none. Kept through
    /// the intermission (the round's survivor); agent 0 is a valid fighter.
    std::array<std::optional<std::uint64_t>, k_max_teams + 1> shootout_fighters{};
    /// k_shootout: the tick the current bout began (the round start or the latest fighter change).
    TickPoint bout_start_tick = tickFromNanos(0);
    [[nodiscard]] bool operator==(MatchState const&) const = default;
};

}  // namespace unbound
