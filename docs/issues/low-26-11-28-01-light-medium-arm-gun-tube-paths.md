# Light and medium arm-slot guns clash with the tube switch paths

Area: arms/animation
Where: `src/unbound/animation/tube_layout.hpp` (`measureTubeArmGun`), `unbound/modelling/suit/suit_geometry.hpp` (light and medium `arm_hang`, 90/180), `unbound/modelling/suit/tube_arms.hpp` (`k_tube_rows`)

On the light and medium the utility arm still hangs its gun straight back, then straight down, and the switching tube gun meets it (`measureTubeArmGun`, measured, not promised):
- [ ] (a) Medium, medium slot: -79.0 mm for every arm gun (chaingun M, in 15.25 ms); impaler S and EX S -88.4 (chaingun M, in 13.5).
- [ ] (b) Light small slot: impaler S and EX S -10.0 (chaingun S, out 135.0); medium small slot: impaler S and EX S -5.0 (out 135.0). Every other arm gun clears (light 13.0, medium 18.0).
The heavy was cleared by holding both segments straight back (90/90); bent hangs that keep the arm inside its soft reach cost the medium-slot paths 16 to 46 mm on the heavy, so the same move needs measuring per suit.
Done when each is cleared, or accepted with its depth recorded and asserted in `measureTubeArmGun`'s Doxygen.
