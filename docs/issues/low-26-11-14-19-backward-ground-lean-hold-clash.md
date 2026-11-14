# Backward ground lean is capped by a gun clash

Area: animation
Where: `src/unbound/animation/body_motion_drive.hpp` `k_ground_lean_back_max`, the hold tables of the medium impaler M and impaler EX M

The on-foot lean leans backward at most 1 degree. At 2 degrees promise E's 16-phase walking sweep (running backward at top speed, view pitch -45) puts the medium impaler M 1.30 mm into the right shin; at 3 degrees 12.40 mm into the right thigh (phase 7/16), and `held_arm_model_test` and the `arm_layout` held search test fail (light and heavy left limb up to 1.62 mm). So a backward run and a hard stop barely lean.

Done when the holds clear at the wanted backward lean and `k_ground_lean_back_max` is raised from 1 degree.
