# Round-based match can stall in intermission with a spectator queue head

Area: server/modes
Where: src/unbound/server/game_server.cpp (promoteFromQueue ~l.811, resetAgent ~l.461, intermission branch ~l.845)

A duelist released mid-match shifts the queue; the next entrant holds a front slot but is still on `k_spectator_team`. `promoteFromQueue` runs only in `k_warmup`, `resetAgent` refuses spectators, and the intermission branch waits on `duelistsPresent()` forever; the same if the queue drops below `team_count`. Found by reading, not reproduced. Reproduce with a test, then promote queue entrants during intermission.
