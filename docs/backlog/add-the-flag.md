first pick-up-able object: the flag
- model a 3m tall pole, with a 1m broad T-bar on top, from that hangs a 1m x 1m colored patch.
- model a minimal flag stand (3m diameter circular plain with a small (0.3m heigh) cylinder in its mid that fits the flag pole)
- add a flag stand to at least dangerous_crossing_t2 (as test balloon), for this, re-model the building to have a rectangular 5x5m tunnel through it from side to side, where the flagstand is in (so the flag is hidden from the bridge)
- player of the opposite team can grab the flag, if they have the normal arm attachment (not a weapon or grappling hook)
  => the flag than overwrites their current loadout, throwing key now throws the flag.
  => flag is held by arm (no animation needed for now, just snap into a holding position) such that the colored flag patch is visible to the top right of the view (blocking not too much view)
- the flag returns to its flagstand after a configurable time (server config) if it is not held
- the flag returns to its flagstand if the carrier touches his own teams flagstand (this results in a score for the capturing team)