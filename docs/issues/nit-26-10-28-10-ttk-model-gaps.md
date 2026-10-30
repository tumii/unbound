# Time to kill is not modelled for mortar at arming range, melee swings and the railgun pouch

Area: weapons, tools
Where: `unbound/kinematics/weapon_ttk.hpp`, `src/unbound/physics/weapon_ttk_sim_test.cc`

The info page's TTK covers slot rows only, point-blank. Gaps:
- Mortar: the blast lands the arming delay after the hit (`guidance/deviation-mortar-fuse.md`); this model is analytic only and the sim test skips the mortar. Sim-check it at arming range.
- Melee: hits to kill only; swing timing is not modelled.
- Railgun: hits to kill only; pouch size and refill are not modelled.

Done when each either has a modelled and sim-checked TTK or the page says why it shows none.
