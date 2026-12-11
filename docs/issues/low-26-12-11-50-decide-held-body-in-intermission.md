# Decide: Should a player stay held in their body during a round's intermission?
Area: rules, server
Where: `src/unbound/rules/match.hpp` (warmup -> live -> intermission); `src/unbound/server/game_server.hpp` (body gates per phase)

At the end of a slice wars round a player stays in their body, held in place, until the next round starts, instead of watching from a camera or roaming.
`MatchState` steps warmup -> live -> intermission (`rules/match.hpp`); the body is kept through the intermission and the next round goes live with fresh bodies in the spawn orbs. P-MOD-01 shows it.
Options: (1) keep the held body; (2) free movement without damage during the intermission; (3) a spectator camera during the intermission.
