# Range bots: leftovers from review

Area: tutorial
Where: `src/unbound/tutorial/bots.{hpp,cpp}`, `src/unbound/tutorial/director.{hpp,cpp}`; the sim's agent collisions (`resolveAgentCollisions`) and match announcements

- (a) Decide: the CORE bots can damage the DEEP ego by collision (`k_collision` above 15 m/s between teams: a dashing light, a heavy or medium falling onto the ego); the plan's "pure targets" guards only fire, throw and melee. Unmeasured whether a dash or fall reaches the threshold.
- (b) Decide: bot deaths appear in the kill feed (`k_kill` match events) and the stats, and the bots are named score rows, like the boss.
- (c) `director.hpp` says the turret is placed "at once" when the heavy rests; on the map it appears ~56 ticks after landing (the arm's throw timing). Name that latency in the doc.
- (d) The plan's "upward dash carries thrust_z +1 in its k_dash action" is checked only at the input level; no test steps an upward dash through the server.
- (e) Script deviations accepted in the series run (D30): bots stand on the hall floor south of the strip floors (not the SW roof `makeSpawnState` would pick), the heavy's hover coasts first (peak ~4.7 m), mediums keep half their energy and brake from 9 m. Any director spawn into a roofed zone without a spawn zone meets the same highest-surface rule (issue 26-07-31-03).

Done when each item is fixed or consciously dropped.
