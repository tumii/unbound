* clipping with near terrain and looking through walls, see screenshots/11-11/ (nvidia, windows)
  - looking through walls is the same on amd/linux
  - the artifacts in the vulcano are confirmed fixed, however
* tutorial: north wall of SW building strange skiing behavior -> ego hangs on it, revisit physics on the cut regions
* tutorial: move A leg wall-ski wall to the East end rather than the West end of the route.
* change loadout flow sometimes feels buggy:
  - when L menu, and clicking SELECT, the spawn request should be updated to take that loadout for its body, even when in spawnhold already, same with M loadout selection and while in spawn hold.
* no message before map change / after successful vote
  => not really a bug but a missing feature: before changing map, the client should show a "switching map to MAPNAME (MODENAME)"
* above was officially implemented, but at least as host you do not see it
* use an empty crosshair while melee active (swinging, holding lance, having melee slot selected; not while holding buckler up)
* buckler shield should cover the capsule, not the full round form (you can shoot through the huge shield without effect which is confusing)
* depth clipping artifacts (structures, like flagstand, on ground, more on nvidia, but also on amd, see: screenshot_20261113_230200.png)
* clipping in third person (looks in/through walls, e.g.: screenshot_20261113_230113.png)
* med/deferred: rabbit_hole dark patches => we will revisit the map and also add the plan to color regions on the map
* minor/only if quick fix available: melee works trough walls/wall-corners
* minor: new flag-reach animation is too passive, when the utility arm can reach beside the head, it should, when it can reach further forward by moving the lower joint and minimizing the margin between head and arm, do so. (This should be mathematically describable, so do the math first (assuming the BODY shape head, which angles the arm joints should be able to use for with flag position (yaw)))
* minor/later if tokens left: update poly count on terrain and models, main thrusters could get a clearer attachment to above rather than extending from the "ass" (word for word, tester).
They could also get a pass on when they can fire (it should be more given the tentacle/antenae rework and could be part of the slight remodel)

