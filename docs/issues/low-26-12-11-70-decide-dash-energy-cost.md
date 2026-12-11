# Decide: Are the light and medium dashes worth their energy in a fight?
Area: movement
Where: `unbound/common/suit/suits.hpp` `dash_energy_cost` (600 / 1400 / 3200); `unbound/kinematics/suit.hpp` `k_dash_jet_efficiency`, `dashImpulse`

A light or medium player in a fight double-taps jet to dodge: the dash takes 60 % (light) or 70 % (medium) of a full bar, leaves no second dash, and moves them about 10.5 m/s (light) or 16 m/s (medium) at once; a heavy pays 80 % for about 32 m/s.
A dash buys `dash_energy_cost / k_energy_drain_per_second` seconds of jetting and delivers it at once at `k_dash_jet_efficiency` (0.9) (`dashImpulse`); the costs are 600 / 1400 / 3200 of pools of 1000 / 2000 / 4000, and the suit table asserts that the share rises from light to heavy (`suits.hpp` static_assert).
Options: (1) keep 600 / 1400 / 3200; (2) a cheaper light and medium dash (for example 500 and 1200), so a dash leaves energy to jet away after it; (3) a larger `k_dash_jet_efficiency` for every suit, so each dash moves further for the same cost. Judged at P-MOV-23.
