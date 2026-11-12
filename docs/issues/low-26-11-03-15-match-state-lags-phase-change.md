# Clients get the match state up to 2 s after a phase change

Area: server, net
Where: `src/unbound/server/game_host.cpp`, `tick`: `encodeMatchState` goes out only on the `k_roster_rebroadcast_ticks` cadence (200 ticks)

A phase change or a starting ready countdown sends no `MatchStateData` of its own, so a joiner's phase and `phase_ends_ns` can be up to 2 s old. With the 3 s ready countdown a joiner may never see the countdown's end as its clock, and after the "GO" banner (an event, on time) its state can still read warmup for up to 2 s. The ready-gate smoke waits `k_roster_rebroadcast_ticks + 50` ticks to read live. High confidence, from review.

Done when a phase change and a countdown start broadcast the match state at once (it is convergent, so an extra send is harmless), and the smoke reads live within a few ticks of the GO event.

Also seen in the map load box: after a vote that changes map and mode, `changeMap` sends no match state, so the joiner's box reads "loading <map>" without the mode (`mode_announced` stays false until the next cadence broadcast).
