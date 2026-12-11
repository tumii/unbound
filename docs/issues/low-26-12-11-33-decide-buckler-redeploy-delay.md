# Decide: is 0.7 s plus the 0.2 s setup the right buckler redeploy delay after a shot?
Area: weapons
Where: `unbound/common/weapon/melee_table.hpp` `meleeCooldown` (the buckler row's cooldown); `unbound/game/buckler.hpp` `k_buckler_setup`; `src/unbound/physics/buckler_step_test.cc` (`k_reraise_ticks`)

A player fighting with the buckler fires from behind it: each shot drops the buckler, and only a fresh press 0.7 s later raises it again, which then blocks after another 0.2 s. Trading shots, the player is open for about 0.9 s after every shot.
A shot drops the buckler; a fresh press is refused until the buckler's melee cooldown ends (`meleeCooldown(k_buckler)`), and a raised buckler blocks only after `k_buckler_setup` (200 ms).
Options: (1) keep 0.7 s + 0.2 s; (2) a shorter cooldown (for example 0.4 s), so fire-and-cover trades faster; (3) a longer one, so firing commits the player. Judged at P-WPN-72.
