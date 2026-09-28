more human-recorded issues than a plan base, but maybe we can cluster from here:

* grappling hook physics
  * TODO: consolidate status quo and then get generate a plan
  * tether goes right through objects
    -> shall instead correctly wrap around corners (max two, break at third point)
    -> i.e., in a case where there are three pillars, if you grapple the middle and pass them on the right side, you would be redirected by the right one (turns you in a circle around), but once the one on the left touches the rope, it is lost.
  * if no target was hit (hit ground or open space), this should be visibly clear
    * open space => grapple flies of, i.e., player end is cut and the whole role leaves your view (flies away)
    * ground => grapple has nothing to grap, is retraced, i.e., grapple's front end comes back to player.
  * feature: grappling hook: model physically correctly like a rubber band that can stretch to a maximum length and excerts a force to the suit attached (assume structures have infinite weight and are not moveable by it); other objects (suits, the flag) have correct Kino dynamic behavior, factoring in the weights and speeds of the involved objects and the acceleration towards each other as well as the hard constraints of the maximum length. I.e., attaching to a fix point while moving past it will lead to a circular turn with radius = max length, two moving bodies will circle each other etc. Hooks is assumed to excert it's force to the center of the player capsule (approximated center of mass) - the attachment point at the end of the arm (top right shoulder slot) is purely visual.

* map pass:
  * flagstands are not accessible on all maps, make a pass over all maps and add accessible flagstands
  * buildings on classic maps? at least try to match the outlines

* balance pass (maybe do that manually...):
  * weapon rating shall factor in splash vs non-splash and knockback. Currently, gren launchers have full dps of disc with larger and more powerful blast => OP
  * decide whether direct hit variant shall have higher rof or higher d per hit
  * increase melee range to (playtest this...) 2m (may scale with suite size?)
  * move weapon damage profile (burst etc.) out of "production code" but rather have them as guidelines enforced in tests


* mini features:
  * extend time in ctf for N minutes if draw at the end (if N = 0, don't extend; during extension, first cap decides; if -1 extend until one has won)
  * crosshairs for all bullet types
    * gren launcher/thumper need longer trail down
    * mortar is similar to gren, but larger still
    * shuriken are similar to disc but with a 2x2 pixel dot in the middle
    * impaler is like disc but vertical , non-ex-tip has a vertical line in the middle
  * add marker turret (deployable with laser, marking the closest enemy and thus providing prediction for all teammates), range 100m, one target at a time, physical tower limits apply for turning, line of sight must be given.
  * add aiming help for grapple:
    * while charging, draw a transparent orb around the player with the grapple's range, indicate hit position with little grapple-colored orb which accounts for ego speed and grapple drop
  * third-person view improvements:
    * change default position to be closer, but still centrally overhead; main issue today is that the ego model blocks the view in this very z-axis-dynamic game
    * add two additional 3rd person view ports, defaulting to over the left and right shoulder with ego slightly to the side. These shall be configurable in the menu and all 3 shall be en-able-able. The key press shall then toggle between the up-to-3 and first person. Add additional keys for switch to first person view and switches to the 3 3rd person views, but they are not set by default.
  

* animations (after remodel)
  * add reload animation for weapons 
  * add arms holding non-in-hand weapons (at back and when forward, in addition to real hands)

playtest findings from 09-26ff runs:
* flag physics improved BUT, when hit mid-air, it pretty much always is catapulted DOWN rather than away from the hit/explosion => is there an artifact due to the multiple hit zones, or in general?

