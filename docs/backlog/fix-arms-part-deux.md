Enabler for the below:
* add command to scale the time of a tick. Shall be settable via menu (but is only a development option -> maybe at new rider to the menu for that), We will use this to slow down the game to have a good look at the animations and timing issues. It shall also allow to stop the time. Bind by default on numpad+, numpad- to speed up, slow down a tick. numpad times resets to default, numpad divide stops time. Increments are always 5% of the normal time (so pressing 20x numpad+ means double the speed)

Current version of the arms shall be improved and general 3d proportions of weapons and backpack brought in line.
* all arms design: the cylinder shall go to the joint-ball's center rather than stopping at its outer radius
* main arm could be shortened to 20/20/40
* main arm idle shall have the long segment hanging down, the degree of freedom for non-collision is the first segment, that may be tilted back, 45 deg should be enough, given that we do changes to the rest of the setup
* the heavy-slot arm is also 20/20 now
* aux arms shall be a bit thinner
* backpack shall be half as thick and a bit broader (the idea is that it is highly integrated into the suit)
* backpack form shall be slightly trapezoid (smaller at the bottom, where the thrusters sit, broader towards the shoulders, where the shoulder thrusters are)
* shoulder thrusters are part of the backpack, i.e., need to be moved inwards
* all thrusters may be split if they model multiple ones, so the heavy main thruster can be four thrusters in a row, allowed by the flatter, thinner pack; but same holds for shoulders (could also be 2 above each other) -> the double/tripple/quadrupple thrusters may clip a bit (at least 1 radius between centers)
* weapon stow positions and animations
  * the lightest slot is lowest on the backpack, smallest pair of arms (similar to today)
  * the lightest weapon is stowed lying horizontally, with its up towards the back (i.e., weapons bottom lies on the backpack). Held front and aft by its arms, weapons front points left.
  * the next larger weapon is stowed in the same manner, but above the smaller one put pointing right.
  * the heavy weapon hangs down like the last arm segment of the utility arm
  * animation does not yet have the circular motion I was asking for:
  * smallest slot equip: left arm lets go, right arm swings the weapon around the right hip (weapon momentarily pointing downwards) and hands it to the real arms
  * smallest slot de-equip: real arms let go (rotating its front to the left), weapon is grabbed by left back arm (at its front) and then brought back around the left hip (momentarily pointing up) into its idle position.
  * medium slot does the same but in reverse order rotating around the other side.
  * heavy slot assumes a rail attached to the weapons bottom.
  * when moving from idle to fireing position, the arm only tilts up a bit while the gun moves forward on the mount. While idle, it is held at its front, while in fireing position, it is held where a normal arm would grip it (trigger position)
  * while we are at positioning things, the laser pointer shall move the left hand of the weapon and point AND with the heavy weapon be always on (and drawn)
  * the model is simple: a box on the left wrist (it is built-into the suit)
  * re-evaluate with the new auxiliary arm setup how long they need to be, the minimum length necessary shall be used
* weapon models:
  * the size of the weapons shall be somewhat normalized, i.e., the bounding boxes (without extensions (e.g., impaler arms)) should be _roughly_ the same AND must be bounded so the weapons fit and are not clipping.
  * each weapon must have a trigger point (somewhere where the natural arm could grip them and fire them) which could be modelled as an additional box that fits into the first of the suit
  * each weapon must physically fit the projectiles it shoots but should not be much larger. The chainguns could be more compact (medium chaingun seemed too large in the tests)
  => this should help with a) the clipping and b) the viewmodel issues
  * held items shall be modelled like they appear later (so when throwing a grenade, it shall be "in hand", when placing a turret, it shall be "in hand" rather than a large box...)
* flag grabbing animation is good, extend the "reaching for" range by an additional meter (pure visual, no extended grabbing reach)
* add pistol reload animation (clip taken out, new clip pushed in, both with left hand) -- can be a simple placeholder (i.e., magazine can appear out of thin air and vanish into it)
* add shotgun reload animation (tilt down both barrels, left arm moves there, tilt up both barrels) -- also placeholder, but something visual for the testers to enjoy as new.

