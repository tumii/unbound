* clipping with near terrain and looking through walls, see screenshots/11-11/ (nvidia, windows)
  - looking through walls is the same on amd/linux
  - the artifacts in the vulcano are confirmed fixed, however
* tutorial: north wall of SW building strange skiing behavior -> ego hangs on it, revisit physics on the cut regions
* tutorial: skiing on wall is sometimes not detected, sometimes hard to achieve -> maybe lower the wall a bit and make it a bit taller.
* change loadout flow sometimes feels buggy:
  - when L menu, and clicking SELECT, the spawn request should be updated to take that loadout for its body, even when in spawnhold already, same with M loadout selection and while in spawn hold.
* no message before map change / after successful vote
  => not really a bug but a missing feature: before changing map, the client should show a "switching map to MAPNAME (MODENAME)"
* med/deferred: rabbit_hole dark patches => we will revisit the map and also add the plan to color regions on the map
* minor/only if quick fix available: melee works trough walls/wall-corners
* minor: new flag-reach animation is too passive, when the utility arm can reach beside the head, it should, when it can reach further forward by moving the lower joint and minimizing the margin between head and arm, do so. (This should be mathematically describable, so do the math first (assuming the BODY shape head, which angles the arm joints should be able to use for with flag position (yaw)))
* minor/later if tokens left: update poly count on terrain and models, main thrusters could get a clearer attachment to above rather than extending from the "ass" (word for word, tester).
They could also get a pass on when they can fire (it should be more given the tentacle/antenae rework and could be part of the slight remodel)

