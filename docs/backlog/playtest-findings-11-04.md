  NOTE: was on net-17 commit
  * render issue nvidia: in crater when NOT looking straight a rough gray outline is seen through the black/orange layer; top of mountain has z issues (same for flagstand slice valley)
  * PRIO1: downhill skiing is BROKEN, steep hills lock sideways!
  * up/down steering on walls while steering too responsive.
  * projectiles sometimes keep flying on one machine but not the other (visual only?)
  * mine was not cleared (only visible for one player, not the other (who initially placed it) -- mine was also inert)
  * duel: initial body does not work (warmup does not kill/get killed and HOST cannot get any points) => general rule: AFTER WARMUP, RESPAWN EVERYONE in their spawn-hold capsule
  * duel: no highlights to click in final score screen (longest midair etc.)
  * arena: no stats up top and highlights did not work (but was after vote map switch on same map with different mode (edge case? at least that worked without loosing the joiner)
  * server side map switch did not take client with it (hangs on old map)
  * flag should get more dampening again (0.2 and 0.1 too low, but cancellation of plane is good)
  * impulse grenades flag drop leaves flag so close to player that it is instantly picked => maybe we can increase the impulse of it in general?
  * dash for light/med too weak -> maybe also weaken upwards FULL compensation of gravity loss (upwards dashes bring very little lift atm)
  * animation nits:
    - when close to someone fireing a railgun, the rail beam does extend also to the back
    - when reaching for flag sometimes clips head)
    - hand rotation when grapping/leaving disc launcher while looking down rotates unnaturally (see screenshots screenshot_20261104_233310 (11, 12))
  * melee:
    * melee weapon shall be named as such (speed lance does not name itself)
    * "normal" melee shall eb called sword
    * shock lance shall be called shock baton (and may get thicker front)
    * normal weapon reach increase to 1.5m (I think it is 1 now)

