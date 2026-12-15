# Live-buffer ghost handover steps up to 20 m for a few chaingun-L rounds

Area: replay (kill-cam, highlight, spooling)
Where: `src/unbound/session/replay_rounds.cpp` (`ReplayRoundQueue::applyGhosts`, sighting anchor)

A ghost flies on the chord from the muzzle to the round's first per-tick sighting, (T0, p0) to (Ta, pa). At Ta, playback switches to the round drawn from the first k_low record. Measured on the client-high files with fires (probe `probes/ghost-4/`), the jump at that switch is at most 0.027 m at p99 for every weapon with at least 10 rounds. Five of 970 chaingun-L rounds jump 4.4 to 19.6 m. These are burst rounds whose first record lies behind the chord.
The chord also flies at 1.20-1.25 times the fire speed, the one-tick lead.

Done when those burst rounds hand over within 0.25 m, or a playtest of P-REP-97 judges the step unnoticeable and this file is closed.
