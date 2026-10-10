# Flag step/blast tests and duplicated pole offset

Area: physics
Where: flag_step tests; flagCentreOffset (flag_step.cpp), flagPoleBaseOf (flag_hit_volume.cpp); flagBlastVelocityDelta tests, world smoke

Tidy the flag step and blast code and tests; done when the pole offset has one definition and the listed test gaps are covered.
- [ ] (a) Flag tests pin literals and miss the return-timer-while-sliding case: Tests pin `10.0` and `20000` literally for the mass share and hit cap instead of reading `k_flag_mass_kg` and `k_flag_hit_max_delta_mm_s`, and no focused test covers the return timer decaying while the flag slides (only the end-to-end smoke test does).
- [ ] (b) Pole offset rounding lives twice (flagCentreOffset, flagPoleBaseOf): The "radius rounded to mm" pole offset lives twice (`flagCentreOffset` in `flag_step.cpp`, `flagPoleBaseOf`), checked only by a round-trip test. Keep one definition.
- [ ] (c) Flag blast tests: unreachable branch, weak -x check, missing criterion: `flagBlastVelocityDelta`'s radius <= 0 branch is unreachable and untested; the world smoke's -x check cannot tell the blast from the contact push (its z check discriminates); the 0.25 ratio is a literal; non-flag pushes bit-identical has no dedicated test; the boundary tests assume radius + pole radius is whole mm.
