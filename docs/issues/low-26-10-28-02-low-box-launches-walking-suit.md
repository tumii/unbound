# A 0.1 m box launches a walking suit

Area: physics
Where: `src/unbound/physics/collision.hpp` (`capsuleBoxOverlap`), structure depenetration and step-up in `physics_world.cpp`

Walking over a 0.1 m tall structure box (the tutorial's old booth pads) catapulted the suit upward instead of letting it step onto the box or bump against it. The tutorial no longer has such boxes, so nothing in a shipped map shows it now; reproduce with a hand-built map: a box 2.5 x 2.5 x 0.1 m on flat ground, each suit walking onto it at walking speed, then at ski speed.

Suspected (unverified): step-up or depenetration at a low box edge resolves upward with the full capsule's penetration, and the vertical correction turns into launch velocity. STATUS's rule applies: a tick may not depenetrate a body further than its own motion plus one body height; fix the face selection, not a clamp.

Done when a suit of every class walks and skis onto a low box without leaving the ground by more than the box height, pinned by a physics test.
