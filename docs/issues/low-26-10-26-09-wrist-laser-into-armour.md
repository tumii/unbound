# Embed the wrist laser into the forearm armour

Area: arms/animation, render-3d
Where: `src/unbound/animation/human_arm_pose.hpp` (`wristLaserBox`, `wristLaserPoint`), `src/unbound/render/entity_effects.cpp` (`addWristLaserBox`)

The wrist laser is drawn as a separate box on the back of the left hand, in the effect colour. It is the most eye-catching thing on the left arm, hides the moment the hand takes the melee grip, and is easily mistaken for the grip. It does not need to be a box on top of the arm.

Done when the laser emitter is part of the forearm armour (no separate box) and the beam starts from it; issue 26-09-30-09 (b) and (c) are re-checked against the new mount.
