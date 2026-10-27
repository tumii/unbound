# Pipe dash leftovers: hole legibility, the pipe's gaps, dash detection

Area: tutorial, maps
Where: `maps/tutorial_source/gen_tutorial.py` (`pipe_gap_clocks`, `pipe_catch_ramp`, `structures`), `src/unbound/tutorial/course.cpp` (`techniqueUsed`, `k_in_zone_after_dash`), `src/unbound/tutorial/steps.hpp`

Done when each item is fixed or decided.

- [ ] (a) **Hole legibility (art critic, should-fix)**: from 10-20 m up the pipe the 10 m floor hole cannot be told from segment 4's near-floor gap; it has the same material and edges as the turning gaps, and the catch ramp is the most visible thing on the floor there, reading as a bridge. The F marker of the signs plan is the planned cue; a corrected picture shows the hole as its own thing from segment 4.
- [ ] (b) **The pipe's existing gaps cut the lesson short**: a light rider holding forward + ski from the mouth falls out at segment 4 (7 o'clock gap over the floor) before reaching the hole; a rider skiing around the hole on the left wall drifts out at segment 12's 9 o'clock gap unless steering back to the middle. Both clocks come from the LCG, unchanged by the dash lesson.
- [ ] (c) **A fringe shock hit counts as a dash**: `techniqueUsed(k_in_zone_after_dash)` takes an overcharge rise without a DamageEvent on the ego as a dash, but a shock blast raises overcharge even when 0 hitpoints are removed (no DamageEvent). Hard to reach in the tutorial today (k_w4); the header's "a shock always comes with a DamageEvent" overstates it. The same heuristic is in `client/game_client.cpp`.
- [ ] (d) **"After the hole" counts**: the `pipe_hole` zone runs to the end of segment 9, so a dash in segment 9 (after the hole) counts; no test dashes on the roof or after the hole.
- [ ] (e) **Docs and look**: `k_in_zone_after_dash`'s doc does not name the K respawn as a director respawn; from outside, the catch ramp hangs under the pipe as a box-shaped fin; a small lip may sit at the ramp's side edges where the round floor of segment 9 rises (unshot); `structures()`'s docstring and return line run past 100 columns.
