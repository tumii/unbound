this plan will have two components, a visual one and a gameplay one.
visually, it makes sense to plan this after the ego viewer/weapon prototype was done, so the agent can inspect its work properly.

gameplay part:
there shall be knockback from the jetpack blast.
this helps the players lift off => first prototype shall use a quadratic approximation of added thrust: at 0 meter (player touching ground in direction of thruster fire), the force shall be doubled. at a configurable heigth (we start with 3m) the effect is 0.
Note that it would also make sense for this force (actually double the range since not reflected from ground but directly from thruster) would affect other players (i.e., if somebody stands behind you if you lift off, they get pushed back a bit)

visual part:
add thursters to model and add better thruster flames.
thrusters are as follows: one large double-flame thruster where the bottom of a backpack would be, two single-flame thrusters at the shoulders for light; medium get a quadruple-flame back and single thrusters at shoulds and boots; heavy get 4-flame back, 2-flame per shoulder, 4-flame per boot (note that two flames mean the force of ONE thruster according to the csvs)
thrusters are modelled as spheres. The sphere has one part cut out (like a sphere cutting a sphere). the surface of that cut always glows in jetpack color.
thruster outlet moves such that it can fire in the direction the thrust vector is pointing. Note that lhs shoulder thrusters do not fire on a move to the left and the other way around. Generally, always the thrusters in the direction of travel are off, the others turn and fire. the big backpack one always turns and always fires.
thruster flames shall be modelled as cones, fitting the thruster outlets. 3meter length of the cone, spike in the direction of thrust.
for dashes, the flames fire very brightly in their color, being clearly distingishable from normal jetting.

where the thrusters hit, the backfire is modelled as transparent sphere with size dependent on distance. 3m radius on zero distance, 0 radius on 3m distance, quadratic scaling.