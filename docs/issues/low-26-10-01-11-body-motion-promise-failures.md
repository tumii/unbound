# Body motion promises fail in specific cases

Area: arms/animation
Where: firingWeaponPose; BodyMotionPromisesTest; body motion standing

Cases where promises fail; done when fixed or exceptions pinned.
- [ ] (b) Standing body promise A fails at exactly -88 degrees: Promise A fails for the standing body at exactly -88 degrees: medium suit, chaingun M, yaw 0, the gun 2.67 mm into the body. `BodyMotionPromisesTest` samples in 5-degree steps and never checks -88; the stride test erases pitch -88 (`std::erase(pitches, -88)`) and the header (`body_motion_drive.hpp` file comment) names the -88 exception in promise A and beside "A to D hold at 1-degree steps". Fix with a standing-motion tweak (render only) or the roll fix, then sample at 1 degree and drop the exception.
- [ ] Diagonal flight clash: with no key at full diagonal speed the swung legs and a hand-held gun on the medium overlap up to 2.5 mm (heavy 1.95); promise C holds the medium and heavy to <= 2.5 mm instead of clear (`AirborneWithTheLegsSwungNoGunEntersTheBody`).
