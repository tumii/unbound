# Decide: medium pistol and revolver let go of the support at very different pitches

Area: arms/animation
Where: `unbound/modelling/suit/steady_pitch.hpp` (side-arm rows from `tools/arm_layout:search --steady`)

- [ ] (a) On the medium the support search gives the pistol -40..50 and the revolver -89..50. At -45 aim the pistol is held one-handed (left hand at the hip) while the revolver keeps the two-handed grip; two side arms in the same hand position switch at very different pitches, which reads as inconsistent (scene viewer, medium, front-left, aim -45). The values are what the search prints for each envelope, so this is a design call: accept per-weapon release pitches, or share one interval per suit for every side arm.
Done when the developer has chosen.
