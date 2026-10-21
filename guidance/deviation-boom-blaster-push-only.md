# The boom blaster pushes only, and its wave grows fast

CSV: `unbound - numbers - weapons.csv` — boom blaster: "expanding fast shockwave" (its dps column says medium; `unbound - weapons - public summary.csv` calls it a "special slowly expanding projectile of pure knockback")
Code: a push with no damage by default (server rule `shockwave_damage_percent` 0; raising it applies that share of the force-to-damage rule to every push), and a wave that grows fast with distance (part radius 150 mm at the muzzle to 1 650 mm at 25 m); where: `unbound/common/weapon/shockwave.hpp`
Why: the developer's backlog ("no damage per se but a lot of knockback"), and "expanding fast shockwave" from the numbers row; a unique weapon outside the knockback scaling of the other weapons
Confirmed by the developer: yes
