# Limb roll snap and roll-bound tests

Area: arms/animation
Where: limb hinge roll; k_limb_degenerate_length; RollBoundTest, generator anatomy rule, roll_rest

Limb hinge roll issues; done when traced and bounded, tests check generator path.
- [ ] (a) Limb hinge roll can snap at the straight threshold: The roll can snap at the straight threshold (up to ~45 degrees for an arm reaching forward); straight roll is unpromised. Also `humanArmPoses` itself produced joint-direction jumps in a probe (a segment direction reversing between 0.1-degree samples, pose step 1.94), not traced to a hold. Trace and remove, or bound the snap in the header ("about 45 degrees" reads as a bound).
- [ ] (b) Roll-bound tests check a copy of the formula and skip cases: `RollBoundTest` checks a copy of the documented e_psi formula, not the generator's code path (worst gap/bound 0.59 arm, 0.52 leg), and skips straddling nodes the generator does decide. The 179 degree cutoff is unreachable inside the domains (beta_max <= about 130 + s_u) and untested. The generator's anatomy rule calls `limbWithinAnatomy` only as an implied extra conjunct, so the interval logic is still a second copy. The antipode-finiteness test never reaches the 1e-300 floor. No header promises the rest pose is inside the arm domain or that the baked `roll_rest` sits near 0 / 180.
