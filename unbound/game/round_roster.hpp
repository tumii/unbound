/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"

namespace unbound {
inline namespace game {

/// \brief Whether a shootout round is running: `kind` is k_shootout and `phase` is live or
///   intermission. While it runs, only the round's current fighters may have bodies (the server:
///   rules/shootout.hpp shootoutBodyAllowed), and a client never asks for a body (the client:
///   ui/duel_spawn.hpp wantsPromotionSpawn). Pure.
[[nodiscard]] constexpr bool shootoutRoundRunning(ModeKind kind, MatchPhase phase) {
    return kind == ModeKind::k_shootout && phase != MatchPhase::k_warmup;
}

/// \brief Whether a mode runs duel's ladder (the front team_count ladder entrants fight; promotion,
///   rotation, forfeit, map level): `life` is k_round_based and `kind` is not k_shootout. The
///   server reads it through rules/match.hpp ladderRounds and GameServer::isDuelist, the client
///   through ui::isLocalDuelist. Pure.
[[nodiscard]] constexpr bool usesLadder(ModeKind kind, LifeKind life) {
    return life == LifeKind::k_round_based && kind != ModeKind::k_shootout;
}

}  // namespace game
}  // namespace unbound
