* tutorial: move A leg wall-ski wall to the East end rather than the West end of the route.
* tutorial: add text that you can zoom in 2d with mouse wheel.
* tutorial: in the shooting booth, when first picking up a heavy weapon: remark popup regrading the targeting laser, and also hint at its availability at all times with [KEY] (middle mouse by default)
* use an empty crosshair while melee active (swinging, holding lance, having melee slot selected; not while holding buckler up)
* buckler shield should cover the capsule, not the full round form (you can shoot through the huge shield without effect which is confusing)
* depth clipping artifacts (structures, like flagstand, on ground, more on nvidia, but also on amd, see: screenshot_20261113_230200.png)
* clipping in third person (looks in/through walls, e.g.: screenshot_20261113_230113.png)
* generate A/B test for nvidia for near clipping
* boom blaster was judged too weak, increase push by 100% (yes, the damage increases, too, still not enough to one-shot a standing light (due to armor, right?) -> in game seldomly all projectiles hit, playtest will judge this)
* nit: melee works trough walls/wall-corners, investigate if there is a quick fix for that

in progress:

x tutorial: north wall of SW building strange skiing behavior -> ego hangs on it, revisit physics on the cut regions
x no message before map change / after successful vote
  => not really a bug but a missing feature: before changing map, the client should show a "switching map to MAPNAME (MODENAME)"
* above was officially implemented, but at least as host you do not see it