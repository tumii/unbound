# Time to kill is not modelled for mortar at arming range, melee swings and the railgun pouch

Area: weapons, tools
Where: `unbound/kinematics/weapon_ttk.hpp`, `src/unbound/physics/weapon_ttk_sim_test.cc`

The info page's TTK covers slot rows only, point-blank. Gaps:
- Mortar: the TTK is analytic only; a point-blank shell is unarmed (`guidance/deviation-mortar-fuse.md`), so the sim test skips it and the page's light TTK reads `0.00 s (1)`. Sim-check it at arming range and consider showing flight to arming.
- Melee: hits to kill only; swing timing is not modelled.
- Railgun: hits to kill only; pouch size and refill are not modelled.

Done when each either has a modelled and sim-checked TTK or the page says why it shows none.
