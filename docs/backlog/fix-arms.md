overhaul arm lengths and placement of weapons

* starting with the main utility arm
  * base placed behind head atop the backpack -> okay as is
  * 3 segments: short-short-long (250mm, 250mm, 500mm)
  * joints: the one between the 2 short only has one dimension of freedom
  * idle position: first segment up, second straight to behind, third hanging straight down.
  * flinging ready position: first segment facing up with 45 degrees back and 45 degrees right, second segment straight to behind, third as first, 45 degree up and back right
  * flinging end position (fireing position): first segment straight up with 45 degrees right, second segment in line, third forms a 90 degree angle with first two, pointing front-right-up
   ( we might change the tilt-right angle of the throw later, consider it a variable to tune, aswell as how far forward the arm reaches -- ideally, it is in sight of ego)
  * if a weapon is attached rather than the utility arm, only apply the first two segments, the weapon is then attached to it, the idle position changes to tilting the weapon back (out of sight) as follows:
    * fireing position has the first segment upward, tilted to the right, 45 degree back, second segment is then 45 degree forward
    * idle position is again first up, second to behind, weapon facing down (like the utility arm segment would)
    * note that the "grip" on the weapon may traverse along the weapon (so while it hangs it grips the very bottom but over the shoulder, it may, e.g., be at the fireing-hand position) => this shall enable more degrees of freedom and different weapon sizes to use the same basic setup
  * the heavy uses a slightly more advanced setup:
    * the utility arm is based on the left top of the backpack
    * the right site holds the 2-segment setup for a weapon
  * utility arm should have roughly the same dimensions for all suits
  * see the provided artwork for thickness, sizes etc. joints do not have to be extra visible
* auxiliary arms should work with 5 120mm segments (for light)
  * idle weapons are held front and aft (that is the case today already) but with minimal silhouette extension (right now there are a few long segments which does not allow for an elegant solution, apparently)
  * idle weapon positions are central in the back of ego. For light the one weapon is in the center, for medium the two weapons almost touch with their tops (currently, they are far to far from the sides)
* flag interaction:
  * when a flag is almost in reach of the utility arm (1 meter before), it extends to try to reach it until its max extension, if it comes into reach, it grabs the flag and pulls it back into the flag idle position: both first segments straight up and third segment straight back. gripped shortly below the cloths, so the pole points down.  We loose the nice visibility of carrying the flag with it, but the 3d model just looked to goofy when it was held slightly in sight.
  * throwing positions are like for grenades (pulling back, throwing over the right shoulder)
  * this is preliminary since clipping with the pole etc. will be an issue, but that is accepted for now.
* deployables (and mines) are not thrown, but held into view (tilted up - tilted forward - straight forward, grabbed turrets at top, hanging there and being placed when releasing F)

* note regarding impaler: it is always grabbed at its thin main box. Maybe add an idle form where the extensions are folded in, to not clutter. we can use this pose and the folding also as reload animation (fold in and out)

* note regarding melee: model shall also be "folded in" while idle (maybe 200mm) and extend only shortly before the swing.