* major issue: any shot projectile behaves unexpected for the user.
  * we have the realistic fireing starting position (at the weapon) and perfect final position (crosshair hits targets exactly in infinite distance) BUT
  * a user expects to hit in the close vicinity if the crosshair is on target.
  * => all weapons shall be handled more centrally -> this hints at defects due to capsule over-estimation => make plan for better suit approx first
* better suit approx
  * provide some (very preliminary) art work
  * model suits as set of capsules
    * arms and legs are two capsules
    * all joints are orbs
    * lower and upper torso maybe blocks (or rounded blocks, if we want to add a primitive...), 
    * head as orb, neck as cylinder
    * feet as lying capsules? (or blocks, or rounded blocks even)
  * adapt positions of thrusters and utility arm
  * no animations for the suit in the first pass, utility arm stays animated, but parameter might change
  * adapt fireing position to fit new model, i.e.
    * over the shoulder positions are just to the side and of the head (=viewport) and slightly above eye level (screen center)
    * normal fireing position in suit's arm reach almost central, slightly to one side (right by default, extension to configurability out of scope)
    * sidearm fireing position mirrored on the other side

* final minor point (to do after other proportions are done): return trajectory of throwing arm (after the throw) looks implausible, make sure it is a valid animation. if possible, allow transitioning directly into the next throwing position (setting the target position and letting the algorithm get you the correct transition from any starting position?)