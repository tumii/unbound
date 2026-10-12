# Arm firing/ready pose clip violations and clearance promise

Area: arms/animation
Where: armFiringViolations, armReadyViolations, armReadyViolationAsserted; k_gun_head, k_arm_gun; LargeDrawClearanceTest (deleted), k_gun_body

Developer decisions; done when decided.
- [ ] (a) Decide: two measured exemptions from the asserted ready clauses. The light's impaler S and EX S touch the helmet (`k_gun_head`) only at looks beyond +-60; the heavy's impaler M, L, EX M and EX L touch the large arm (`k_arm_gun`, side -1) at every look. Both are exempt in `armReadyViolationAsserted` and counted as measured. Accept, or ask for a fix (gun mount or a re-search). With the 200 mm arm every shipped-row ready entry is measured, not asserted (issue 26-10-12-00); decide this together with it.
- [ ] (b) Large-gun draw 20 mm helmet clearance promise dropped: `LargeDrawClearanceTest` (every large gun keeps 20 mm from the helmet during the draw at -45..+45) was deleted with `k_large_draw_bow_mm`. `k_gun_head` now asserts no gun inside the helmet at every pitch, but no clearance margin. Restore a clearance test or accept penetration-only.
