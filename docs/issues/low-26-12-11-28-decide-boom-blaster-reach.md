# Decide: is the boom blaster's 35 m reach right?
Area: weapons
Where: `unbound/common/weapon/shockwave.hpp` (`k_shockwave_extensions` `range`, push falloff `1 - d / range`)

A heavy with the boom blaster fires at a light 32 m away: the wave still reaches it and nudges it. In a fight that makes the gun a mid-range push tool rather than a close-range one.
Each part's push falls off linearly to zero at `range` (35 m) of nominal flight and deals that push's blunt hitpoints (`shockwave.hpp`), so the far end pushes and hurts little but still moves light suits and flags.
Options: (1) keep 35 m; (2) shorten it (for example 25 m), so the wave is a close-range tool; (3) keep the reach and steepen the falloff, so beyond about 20 m it only nudges. Judged at P-WPN-30.
