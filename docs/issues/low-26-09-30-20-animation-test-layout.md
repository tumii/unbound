# Reorganise animation tests

Area: build/hygiene
Where: src/unbound/app/skeleton_pose_test; walking A/D test (src/unbound/animation/weapon_clearance_test.cc)

Done when each item below is fixed.

- [ ] (b) The leg `stepWorld` smoke (`LimbHingeSmokeTest`) lives in `//src/unbound/app:skeleton_pose_test`, not `//src/unbound/animation:body_motion_test`: an animation test target reaching `//src/unbound/physics:sim` is an `animation -> physics` edge `scripts/dependency_rules.txt` does not allow.
- [ ] (c) The walking A/D test (`WalkingAtEveryPitchNoGunEntersTheBodyAndTheRightHandReachesTheGrip`, weapon_clearance_test) samples 4 phases, forward and right travel, yaw 0; the 8-direction 1/16-phase claim rests on a throwaway probe. At its full pitch set 8 directions x 16 phases x 2 yaws cost about 64 times the test's 34 s, past the large timeout, so it needs a reduced pitch set or its own target.
