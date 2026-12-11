# Decide: is 2 energy per blocked hitpoint too cheap for the heavy's buckler?
Area: weapons, suits
Where: `unbound/game/buckler.hpp` `k_buckler_energy_per_hitpoint`, `bucklerBlock`; `unbound/common/suit/suits.hpp` (`energy` per suit)

A heavy raising the buckler against a shooter absorbs every frontal hit into its energy bar. With a full bar it blocks as much damage as four of its own body shields before the buckler falls, which may make a heavy with a buckler nearly unkillable from the front.
Every suit pays `k_buckler_energy_per_hitpoint` (2) energy per absorbed hitpoint (`bucklerBlock`); the heavy's energy pool is 4000, the medium's 2000 and the light's 1000 (`suits.hpp`), so the same factor gives the heavy four times the light's block.
Options: (1) keep 2 for every suit; (2) a per-suit factor that gives every suit about the same block (for example light 2, medium 4, heavy 8); (3) cap the absorbed hitpoints per raise. Judged at P-WPN-69.
