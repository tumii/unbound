# Body motion promises fail in specific cases

Area: arms/animation
Where: firingWeaponPose; BodyMotionPromisesTest; body motion standing

Cases where promises fail; done when fixed or exceptions pinned.
- [ ] (a) With body_motion off the right hand misses some grips: With `body_motion = off` the right hand misses the light side-arm thumper from +53 degrees (up to 35.4 mm) and the heavy chaingun M at +80..+83 (0.4 mm); documented in `firingWeaponPose`. Decide whether to fix or keep.
- [ ] (b) Standing body promise A fails at exactly -88 degrees: Promise A fails for the standing body at exactly -88 degrees: medium suit, chaingun M, yaw 0, the gun 2.67 mm into the body. `BodyMotionPromisesTest` samples in 5-degree steps and never checks -88, so the file comment's "verified at 1-degree steps" is wrong there; the stride test erases pitch -88 (`std::erase(pitches, -88)`) and the header states promise A for -89..+89 with the -88 exception side by side. Fix with a standing-motion tweak (render only) or the roll fix, then sample at 1 degree and drop the exception.
