# Decide: carrier-kill points after the victim respawned

Severity: low
Area: rules

A victim counts as a carrier for `k_carrier_kill` / `k_carrier_assist` points when it held an enemy flag within the last 5 s (`StatsMemory::last_carry`, `src/unbound/rules/match_stats.cpp` `foldDeathPoints`). `last_carry` is pruned by time only and survives the victim's death, so with the 1 s default respawn a carrier killed at t, respawned at t+1 and killed again at t+4 without touching a flag pays the second killer and every damager carrier points; a capturer killed within 5 s of capturing also counts.
The plan's wording ("held an enemy flag within the last 5 s") allows it; its acceptance criterion pictured a carrier who dropped the flag and is still alive.
Related divergence: the carrier-assist points take assisters from `lives[v].damagers` and the carrier test from `last_carry`, while the existing `carrier_kills` / `carrier_assists` counts use `life.carried_flag` and `carrier_damagers`, so counts and points can disagree.

Decide: keep, or clear `last_carry` on the victim's death (and/or after a capture), and whether points and counts should share one carrier test.

Decided: clear `StatsMemory::last_carry` on the victim's death and on a capture; the carrier points and the `carrier_kills` / `carrier_assists` counts share one carrier test.
