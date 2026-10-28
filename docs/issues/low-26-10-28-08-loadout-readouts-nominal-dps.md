# Loadout screen, browser loadout tab and signs show the rated DPS, not the sim's

Area: ui, game
Where: `unbound/game/loadout_stats.hpp` (`LoadoutStats::dps`)

The info page's weapon cards read `sustainedDps` from `unbound/kinematics/weapon_ttk.hpp`: direct-hit damage (impact and blast) on the sim's 10 ms tick grid. The loadout screen, the browser loadout tab and the wall signs still show `nominalDps` from the rating, which ignores the ex-tip impaler's impact part and the cooldown rounding to the tick, so the two readouts disagree for some rows. `//unbound/game` cannot reach `k_physics_tick_ns` in `//unbound/kinematics`.

Done when every DPS readout in the game shows the same number as the info page (the tick reachable from game, or the readout computed in kinematics and passed in).
