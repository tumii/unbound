# Each CSV thruster is drawn as a mirrored pair of orbs

CSV: `unbound - armors - public summary.csv` / `unbound - numbers - armors.csv` — column `#thrusters` per suit
Code: the suit draws `2 * describe(type).thruster_count` thruster orbs, one left/right pair per CSV thruster; where: `unbound/modelling/suit/suit_thrusters.hpp` (`k_suit_thruster_tables`, `suitThrusters`)
Why: the pair keeps the suit symmetric; the count was kept at twice the CSV figure ("keep 2x")
Confirmed by the developer: yes
