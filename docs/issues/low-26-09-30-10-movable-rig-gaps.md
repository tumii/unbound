# Movable body rig: meleeBladePose has no body motion

Area: arms/animation
Where: meleeBladePose (src/unbound/animation/weapon_motion.hpp)

- [ ] (d) `meleeBladePose` has no motion: the blade's rear can leave the left hand when its world target is out of reach of the moved shoulder. Done when the blade follows the posed body (clamping the tip or following the hand is a design choice) and a test covers it under a non-zero `BodyMotion`.
