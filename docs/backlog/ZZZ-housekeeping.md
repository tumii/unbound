more human-recorded issues than a plan base, but maybe we can cluster from here:


* major next: grappling hook physics
  * TODO: consolidate status quo and then get generate a plan
  * tether goes right through objects
    -> shall instead correctly wrap around corners (max two, break at third point)
    -> i.e., in a case where there are three pillars, if you grapple the middle and pass them on the right side, you would be redirected by the right one (turns you in a circle around), but once the one on the left touches the rope, it is lost.
  * if no target was hit (hit ground or open space), this should be visibly clear
    * open space => grapple flies of, i.e., player end is cut and the whole role leaves your view (flies away)
    * ground => grapple has nothing to grap, is retraced, i.e., grapple's front end comes back to player.
  * feature: grappling hook: model physically correctly like a rubber band that can stretch to a maximum length and exerts a force to the suit attached (assume structures have infinite weight and are not moveable by it); other objects (suits, the flag) have correct Kino dynamic behavior, factoring in the weights and speeds of the involved objects and the acceleration towards each other as well as the hard constraints of the maximum length.
  I.e., attaching to a fix point while moving past it will lead to a circular turn with radius = max length, two moving bodies will circle each other etc.
  Hooks is assumed to exert it's force to the center of the player capsule (approximated center of mass) - the attachment point at the end of the arm (top right shoulder slot) is purely visual.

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
  * wrist laser into armor, no separate box please
  * shotgun reload hand pose (fist is better than holding hand)
  * rail below shoulder weapons to thick, shall be half the width
  * flag cloth shall glow
  * drop: spawn zones must be far larger (take lower/upper 20% of the map)
  * skatepark: ragged edges at crack (screenshot_20261012_080421.png)
  * skatepark: spawn points must be far larger (take full 20% side-length rounded corners each)
  * investigate homepage damage tables
  * trajectory predictor: use 10ms steps? should suffice...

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
