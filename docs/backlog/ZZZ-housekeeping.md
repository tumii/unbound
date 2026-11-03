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

