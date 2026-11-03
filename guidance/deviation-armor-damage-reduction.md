# Armor shrugs off a little of every hit

CSV: `unbound - numbers - armors.csv` — column `armor [hitpoints]`
Code: a passive reduction of 1 / 2 / 4 hitpoints (light, medium, heavy) on each damage instance that reaches armor; each pellet, blast, shockwave part and melee swing pays it once; never on the shield, landings or crashes; where: `armor_damage_reduction` in `unbound/common/suit/suits.hpp`
Why: disc S blast is exactly half of a light's pool, so two full splashes would kill; with the reduction it takes three (5 on a medium, 9 on a heavy), direct hits stay at two on a light, and aim pays
Confirmed by the developer: yes
