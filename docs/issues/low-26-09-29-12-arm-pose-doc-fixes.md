# arm_pose.hpp and arm constants documentation fixes

Area: arms/animation
Where: physics/arm_pose.hpp; k_arm_release_offset; k_arm_hold_in_view_azimuth_deg; idle/pair arm lengths; derivedArmReleaseOffset, scene viewer nameplate

Doc and derivation fixes around the arm pose constants; done when each comment is correct and references source constants.
- [ ] (a) Heavy release-reach bound above stop line; arm_pose.hpp light figure wrong: The heavy's release-reach triangle bound is 764 mm, above the 750 mm stop line (the real reach, about 608 mm, holds the 800 mm contract). The light's figure in `arm_pose.hpp` (~316) should read 214 + 415 = 629 mm, but says 405. Correct the comments/derivation.
- [ ] (b) k_arm_release_offset Doxygen and test repeat pose constants: `k_arm_release_offset`'s Doxygen and a test repeat pose's 35 degrees / 10 degrees in modelling; drift is only caught by the 0.5 mm level-release check. Reference the source constants instead.
- [ ] (c) k_arm_hold_in_view_azimuth_deg brief and unverifiable minimality: The brief of `k_arm_hold_in_view_azimuth_deg` only points at its sibling; the minimality of the idle and pair arm lengths is not re-verifiable because no probe was kept. State the rationale and add a probe/test.
- [ ] (d) Utility-arm-layout nits: `derivedArmReleaseOffset` (modelling) repeats animation's 35/10 degree throw tilt and lean (sanctioned); the outgoing pistol floats ahead of the right shoulder mid-switch in every hand-over shot (side-arm return path); the scene-viewer nameplate covers the arm gun.
