# arm_pose.hpp and arm constants documentation fixes

Area: arms/animation
Where: k_arm_hold_in_view_azimuth_deg; idle/pair arm lengths; derivedArmReleaseOffset, scene viewer nameplate

Doc and derivation fixes around the arm pose constants; done when each comment is correct and references source constants.
- [ ] (c) k_arm_hold_in_view_azimuth_deg brief and unverifiable minimality: The brief of `k_arm_hold_in_view_azimuth_deg` only points at its sibling; the minimality of the idle and pair arm lengths is not re-verifiable because no probe was kept. State the rationale and add a probe/test.
- [ ] (d) Utility-arm-layout nits: `derivedArmReleaseOffset` (modelling) repeats animation's 35/10 degree throw tilt and lean (sanctioned); the outgoing pistol floats ahead of the right shoulder mid-switch in every hand-over shot (side-arm return path); the scene-viewer nameplate covers the arm gun.
