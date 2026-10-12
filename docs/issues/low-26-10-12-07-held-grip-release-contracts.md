# Held grip release: unchecked hand, unbounded palm step, overclaimed motions

Area: arms/animation
Where: src/unbound/animation/human_arm_pose.hpp (`settledHoldArms`), src/unbound/physics/weapon_pose.hpp (grip contract), src/unbound/animation/held_arm_model.hpp, held_arm_smoke_test, human_arm_pose_test

- [ ] (a) A releasing right hand is not checked against the held gun. `k_arm_gun` excludes `k_hand`, and weapon_pose.hpp's "the hand may leave the gun, but no arm passes through it" leaves the hand open. Add the promise (the right hand's boxes against the gun parts above the grip top, the trigger-box contact exempt at full weight) and a test, or state that the hand is exempt.
- [ ] (b) No header bounds the right palm's step per pitch across the grip release. `SettledHoldArmsEasedGripTest.AcrossTheBandTheHoldSwitchesAtOneHalfAndThePalmEases` asserts 25 mm per 0.1 degree, copied from the left palm's documented bound, and only on a synthetic top of 30. Put the bound into the eased-grip paragraph and sweep the real tops (`gripPitchTop`, 55 to 75).
- [ ] (c) weapon_pose.hpp and `settledHoldArms` claim the grip within 19/20 of reach up to the grip top in every motion family. The full held set samples skiing, airborne and crouch only at -45, 0 and 45, and the smoke test sweeps standing and walking at 3 m/s. Either scope the sentence or add steep pitches to the driven set.
- [ ] (d) held_arm_smoke_test checks that the eased or ready right wrist target stays within `k_hold_reach_fraction` above the top; no header promises it. Add the sentence or limit the check to at and below the top.
- [ ] (e) `HumanArmReachTest.TheRightShoulderReachesTheGripOfEveryHandHeldWeaponAtEveryPitchUnderTheStandingMotion` is measured only: its gate `k_standing_reach_holds` is all false, and its name and comment describe a reach-based release. Rename or delete it in favour of A4.
- [ ] (f) The `GripPitchEntry` brief in the modelling header cites the animation constant `k_steady_release_pitch_band`, whose value animation owns.
