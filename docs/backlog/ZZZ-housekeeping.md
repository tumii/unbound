more human-recorded issues than a plan base, but maybe we can cluster from here:

* map pass:
  * flagstands are not accessible on all maps, make a pass over all maps and add accessible flagstands
  * buildings on classic maps? at least try to match the outlines

* balance pass (maybe do that manually...):
  * weapon rating shall factor in splash vs non-splash and knockback.
    Currently, gren launchers have full dps of disc with larger and more powerful blast => OP
  * decide whether direct hit variant shall have higher rof or higher d per hit
  * increase melee range to (playtest this...) 2m (may scale with suite size?)
  * move weapon damage profile (burst etc.) out of "production code" but rather have them as guidelines enforced in tests

* minor: 
  * evaluate: how much work would an arm server (raspi/android) be? -- and: measure the performance the current server has first (does it do superfluous work?)
  * evaluate: how to release for linux (without building there) in the best way (as portable as possible)

* features:
  * animations shall always work with a target position rather than a fixed pose, i.e., a transition between 2 animations is not a teleport but a change of movement from the current state (this is pure visualization only)
  * animations - add reload animations for all weapons
  * revisit netcode, in detail (understand status quo vs vision)
  * arch pass: do same for session as was done for main

* playtest findings 11-04 (net17)
  * render issue nvidia: in crater when NOT looking straight a rough gray outline is seen through the black/orange layer; top of mountain has z issues (same for flagstand slice valley)
  * downhill skiing is BROKEN, steep hills lock sideways!
  * up/down steering on walls while steering too responsive.
  * projectiles sometimes keep flying on one machine but not the other
  * mine was not cleared
  * duel: initial body does not work (warmup does not kill/get killed and HOST cannot get any points)
  * duel: no highlights to click (longest midair etc.)
  * arena: no stats up top and highlights did not work (but was after vote map switch on same map with different mode (edge case? at least that worked without loosing the joiner)
  * server side map switch did not take client with it (hangs on old map)
  * flag should get more dampening again (0.2 and 0.1 too low, but cancellation of plane is good)
  * animation nits:
    - when reaching for flag sometimes clips head)
    - hand rotation when grapping/leaving disc launcher while looking down rotates unnaturally (see screenshots screenshot_20261104_233310 (11, 12))

