# Going live from warmup does not clear what warmup left behind

Area: rules, server
Where: `src/unbound/rules/match.cpp` `MatchCall::beginRound` (the warmup -> live edge emits only `RefillPouches`, plus `ResetFlags` from the go-live path); the intermission -> warmup reset in `MatchCall` (team scores, `agent_kills`) runs when warmup starts, not when it ends; `rules/match_stats.hpp` (`resetMatchStatsTable`, `clearStatsLivesAndWindows`); `src/unbound/server/game_host.cpp` `GameHost::respawnForLive`

Developer decision: going live from warmup clears everything warmup produced, so the live phase starts as a clean match: deployables (mines, marker turrets), team scores and per-agent kill tallies, match stats and award inputs, and whatever else a warmup fight leaves in match or world state. Today deployables placed in warmup stay into live, and `GameServer::resetAgent` trims each respawned body's pouch by its owner's live deployables, so a mine-layer starts live short; warmup kills and stats can also carry into live.

Done when the warmup -> live edge (every mode with a warmup, hosted and local play) clears deployables, scores, kill tallies and match stats, every body starts live with a full pouch, and a test pins each of these.
