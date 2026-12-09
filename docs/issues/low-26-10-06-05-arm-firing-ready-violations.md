# Arm firing/ready pose clip violations and clearance promise

Area: arms/animation
Where: armFiringViolations, armReadyViolations, armReadyViolationAsserted; k_gun_head, k_arm_gun; LargeDrawClearanceTest (deleted), k_gun_body

Done when the heavy's large-arm exemption is fixed.
- [ ] (a) The light's impaler S and EX S touch the helmet (`k_gun_head`) only at looks beyond +-60, an accepted exemption. Open: the heavy's impaler M, L, EX M and EX L touch the large arm (`k_arm_gun`, side -1) at every look. Both are exempt in `armReadyViolationAsserted` and counted as measured. Fix the heavy's (gun mount or a re-search).
