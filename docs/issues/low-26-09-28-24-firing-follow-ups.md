# Late-fire switch gating, chaingun spin during switch, throw arm

Area: weapons
Where: `src/unbound/physics/hand_weapons.cpp` (`takeFire`'s late `k_fire` loop, `takeSlotSwitch`), `src/unbound/physics/melee_step.cpp` (`takeMelee`'s late `k_melee_swing` loop); chaingun barrels; throwing arm

(1) Late authored fires are not gated by a switch in progress. (2) Chaingun barrels spin during a switch. (3) The throwing arm's return trajectory and throw origin need rework. (4) Late fires and late swings are not limited by their own cooldowns: each late action only raises the cooldown with `max`, so any number of late fires in one tick are admitted, limited only by rounds and energy (a client could empty a magazine in one tick); the server caps one agent's authored actions per action tick at `k_max_authored_actions_per_tick` (`GameServer::queueActions`), which bounds the burst but not the spacing.

Decided (plan-sized): (1) a late fire inside a switch is rejected by the same switch-remaining rule; (2) the chaingun spin holds at 0 while switching; (4) `takeFire` and `takeMelee` enforce cooldown spacing between authored ticks. (3) stays open.
