# A live round sighted per tick but ending between k_low records stops at its sighting

Area: replay (kill-cam, highlight, spooling)
Where: `src/unbound/session/replay_rounds.cpp` (`ReplayRoundQueue::applyGhosts`, anchor choice)

In the live buffer, when a round has a sighting, that sighting is its anchor and takes priority over its end event. If the per-tick world saw the round at Ta, and the round ended at Te > Ta before the next k_low record, the ghost flies from the muzzle to pa over [T0, Ta). After that, no world holds it, so its end event is ignored. `RoundLedger` then ends it at the last ghost position. The flight from Ta to Te and the impact point are never drawn.
This is the short-range chaingun case: rounds live 2 ticks at p50, and remote rounds are first held 4-5 ticks late.

Done when such a round flies on from its sighting to its end event, for example by chaining on to the end anchor once the reader holds no record of it, and a test pins that it is drawn on [Ta, Te].
