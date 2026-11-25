# Legs do not move forward for the mains' down-forward jets; flames pass the legs and the heel orbs

Area: animation, render-3d
Where: src/unbound/animation/thruster_exhaust.hpp isThrusterObstacle (leg rule), isThrusterOrbObstacle (heel-orb rule); the pose for down-forward thrust

The mains may fire forward and down: leg parts and the heel orbs do not block that exhaust (`isThrusterObstacle` with a role and an exhaust, `isThrusterOrbObstacle`), so flames may also pass the heel orbs on the boots. The pose does not move the legs forward, so the drawn flames run through the thighs. From the side, a lower main's flame enters the back of the thigh and comes out of its front. From behind, the outer flames vanish into the thighs about 10 cm below the orb. On the light, one flame shows only as a short stub. From the knee down, the flames read as in front of the shins. Shots: `generated/sv/backside-main-fields/t*_upback_side/400.png`, `t*_upback_back/400.png`, `t*_upback_q/400.png`. Done when the legs move forward (or apart) for a down-forward exhaust so the flames pass in front of them, or the developer accepts the pass.
