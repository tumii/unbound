# Grapple shots follow the grenade pouch

CSV: `unbound - numbers - weapons.csv` — grapple shots: "1/2/2"; `unbound - weapons - public summary.csv` — "as many shots as grenade slots"
Code: the public summary's reading, 3/4/5 shots; where: `unbound/common/weapon/grapple.hpp` (`k_grapple`), the arm pouch
Why: the tutorial's leg E and a full pouch on every respawn are built on the pouch count; 1/2/2 is untested and may leave a light with too few casts
Playtest: whether 3/4/5 is too many casts in a match, and whether a light can do with fewer
