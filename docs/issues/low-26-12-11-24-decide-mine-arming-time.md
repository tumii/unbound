# Decide: is 3 s long enough for every suit to clear its own mine?
Area: weapons, deployables
Where: `unbound/game/deployable.hpp` `k_mine_arm_delay_ns`, `k_mine_arm_fraction_percent`; `src/unbound/physics/deployable_step.hpp` `stepMine`

A player drops a ground mine at their feet and walks off. The mine gives its placer no grace: if the player is still inside its capture radius when it arms, the mine alerts and explodes as they leave. A heavy walks slower than a light, so the same delay may be enough for one suit and not for another.
Every mine arms `k_mine_arm_delay_ns` (3 s) after it settles, for every suit; its capture radius is the grenade blast radius times `k_mine_arm_fraction_percent` (80 %) (`stepMine`).
Options: (1) keep 3 s for all; (2) a per-suit delay (longer for the heavy); (3) a placer grace: the placer never trips its own mine while it is within the radius at arming. Judged at P-WPN-02.
