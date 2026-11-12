more human-recorded issues than a plan base, but maybe we can cluster from here:

* map pass:
  * flagstands are not accessible on all maps, make a pass over all maps and add accessible flagstands
  * buildings on classic maps? at least try to match the outlines

* balance pass (maybe do that manually...):
  * move weapon damage profile (burst etc.) out of "production code" but rather have them as guidelines enforced in tests

* minor: 
  * evaluate: how much work would an arm server (raspi/android) be? -- and: measure the performance the current server has first (does it do superfluous work?)
  * evaluate: how to release for linux (without building there) in the best way (as portable as possible)
  * maps should be automatically copyied to bazel-bin/maps on building `//...`

* features:
  * animations shall always work with a target position rather than a fixed pose, i.e., a transition between 2 animations is not a teleport but a change of movement from the current state (this is pure visualization only)
  * animations - add reload animations for all weapons; these do not need to involve the other hand but can also be "passive" like the one for the impaler variants.
