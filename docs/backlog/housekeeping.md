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
  * grenade slot recovery shall persist over respawns (to circumvent rail-cheese => fireing 5 times, respawn, fire 5 times,... or fast deployable replacements)
  * 

* animations (after remodel)
  * add reload animation for weapons 
  * add arms holding non-in-hand weapons (at back and when forward, in addition to real hands)

playtest findings from 09-26ff runs:
* flag physics improved BUT, when hit mid-air, it pretty much always is catapulted DOWN rather than away from the hit/explosion => is there an artifact due to the multiple hit zones, or in general?
* looking straight down glitches (directions seem unclear)
* looking straight up: arms block view
* impaler needs holding points on the weapon, not its bounding box

