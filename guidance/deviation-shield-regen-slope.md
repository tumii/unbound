# Shield regenerates along e^(1 + 1.5 t), not e^(1 + 4.5 t)

CSV: `unbound - numbers - armors.csv` — shield: "after 3[s] no dmg: e^(1+4.5 t)"
Code: after the 3 s delay the regen rate follows e^(1 + 1.5 t) hp/s, so an empty shield refills in about 3.5 s; where: `src/unbound/physics/physics_world.hpp` (`shieldRegenRateHpPerSecond`, pinned by `ShieldRegenRateHpPerSecondTest`), `unbound/game/shield.hpp` (`k_shield_regen_delay`)
Why: the CSV's slope refills an empty shield in about 1.5 s, which read as too fast
Confirmed by the developer: yes (the code is the truth; may be revisited)
