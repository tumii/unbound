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
  * skatepark: ragged edges at crack (screenshot_20261012_080421.png)
  * skatepark: spawn points must be far larger (take full 20% side-length rounded corners each)
  * build system: see to it that gtest is included as system library (should suppress the external/googletest+/googletest/include/gtest/gtest-printers.h:528:35: warning: implicit conversion from 'char8_t' to 'char32_t' may change the meaning of the represented code unit [-Wcharacter-conversion]
 etc. warnings, if that does not help, ignore the warning for that package)

* features:
  * add weapon: speed lance
  * animations shall always work with a target position rather than a fixed pose, i.e., a transition between 2 animations is not a teleport but a change of movement from the current state (this is pure visualization only)
  * animations - add reload animations for all weapons
  * extended scoreboard is shown at game end, showing interesting statistics, e.g., number of midairs, longest hang-time midair, fastest grab, etc.
    * evaluate if we can have a picture-in-picture replay player here so the scenes can be seen -> this would imply we recall "the best" events and mark them also in the replay/timeline, clicking on a stat would jump the player to the kill-cam, or a grab cam (that shows the setup of the route in faster time and the grab again in slowmo etc.)
  * revisit netcode, in detail (understand status quo vs vision)
  * story draft to page / rework art / decide on arms/flags style
  * three faction armors
  * arch pass: do same for session as was done for main

