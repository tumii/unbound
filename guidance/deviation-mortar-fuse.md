# Mortar shell arms early and bounces before it explodes

CSV: `unbound - numbers - weapons.csv` — mortar: "explodes on impact after min 2s"
Code: the shell arms 0.5 s after launch and bounces for 1 s before it explodes; where: `unbound/common/weapon/fuse.hpp` (`Fuse` of the mortar), `src/unbound/physics/projectile.hpp` (`MortarShell`)
Why: tuned for play; the CSV row is to be updated by the developer
Confirmed by the developer: yes
