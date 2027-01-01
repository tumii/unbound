/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"

// Spawn-on-promotion, the client half of a round-based ladder: the server puts
// an entrant into a duelist slot but never builds it a body, so warmup (and
// every between-rounds intermission) waits for a duelist that never arrives
// unless the promoted client asks to spawn. Pure and renderer-free, so the
// rule is unit-testable without a session.
namespace unbound::ui {

/// \brief What the local player's spawn decision is measured against, all of it
///   server-authoritative: the mode's life kind, the team the server has us on
///   (0 = none, k_spectator_team = spectating), whether we have a body, and the
///   (phase, round) the server is in.
struct DuelSpawnState {
    bool round_based = false;
    std::uint8_t team_id = 0;
    bool has_body = false;
    MatchPhase phase = MatchPhase::k_warmup;
    std::uint32_t round_index = 0;
    /// \brief Whether the JOIN FUNNEL has confirmed a spawn this session (a real
    ///   team/loadout/spawn-point pick, not the server's own ladder bookkeeping) that can still be
    ///   replayed: its spot is not lost (the session's pickStillUsable).
    /// \detail Without this, a team landing on the server BEFORE the funnel is walked
    ///   -- the ladder's own queue can do this on promotion, independent of any
    ///   click -- would read as "promoted, bodiless, go" and auto-spawn at
    ///   whatever placeholder state the caller happened to be holding, skipping
    ///   loadout and spawn-point entirely.
    bool has_confirmed_spawn = false;
    /// \brief shootoutRoundRunning(mode, phase) of the server's match (game/round_roster.hpp):
    ///   while set the server builds every body itself (its fighters) and refuses all others,
    ///   so the client never asks.
    bool shootout_round_running = false;
};

/// \brief Whether the server has promoted us into a duelist slot and left us bodiless
///   -- the state nothing but a spawn request resolves.
/// \detail A live round is excluded: an eliminated duelist is bodiless there by
///   design and the server refuses it a body until the round ends. Also excluded:
///   no confirmed, still usable spawn -- a promotion is only ever a REPLAY of a spawn the
///   funnel already produced, never a substitute for walking the funnel the first
///   time. Also excluded: `shootout_round_running` -- in a running shootout round a bodiless
///   player waits for its turn (shootout warmup asks as before, so a player out of the last
///   round respawns at its last pick when the next match's warmup begins).
[[nodiscard]] inline constexpr bool wantsPromotionSpawn(DuelSpawnState const& state) {
    return state.round_based && !state.shootout_round_running && state.has_confirmed_spawn &&
           !state.has_body && state.phase != MatchPhase::k_live && state.team_id != 0 &&
           state.team_id != k_spectator_team;
}

/// \brief How long an unanswered intent waits before asking again.
/// \detail The request rides the reliable stream, but its answer, a Welcome, is a plain
///   datagram, and warmup will not end without us: a lost Welcome must not strand the whole
///   ladder.
inline constexpr std::int64_t k_duel_spawn_retry_ns = 1'000'000'000;  // 1s

/// One spawn intent per promotion, not one per frame: the intent re-arms when
/// the server moves to a new (phase, round) -- the warmup or intermission that
/// promoted us -- or once the retry interval has passed unanswered.
class DuelSpawnIntent {
   public:
    /// True on the call a spawn request should be sent. `now_ns` is any
    /// monotonic clock the caller already has.
    [[nodiscard]] bool poll(DuelSpawnState const& state, std::int64_t now_ns) {
        if (state.phase != m_phase || state.round_index != m_round_index) {
            m_phase = state.phase;
            m_round_index = state.round_index;
            m_sent = false;
        }
        if (!wantsPromotionSpawn(state)) return false;
        if (m_sent && now_ns - m_sent_at_ns < k_duel_spawn_retry_ns) return false;
        m_sent = true;
        m_sent_at_ns = now_ns;
        return true;
    }

   private:
    MatchPhase m_phase = MatchPhase::k_live;
    std::uint32_t m_round_index = 0;
    bool m_sent = false;
    std::int64_t m_sent_at_ns = 0;
};

}  // namespace unbound::ui
