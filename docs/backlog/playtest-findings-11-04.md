NOTE: was on net-17 commit
  * render issue win/nvidia: in crater when NOT looking straight a rough gray outline is seen through the black/orange layer; top of mountain has z issues (same for flagstand slice valley) => try to evaluate what is different in the crater, you may create an extra test map so a windows/nvidia tester can try to check any hypothesis



done:
  x PRIO1: downhill skiing is BROKEN, steep hills lock sideways!
  x up/down steering on walls while steering too responsive.

  x netcode woes:
    - projectiles sometimes keep flying on one machine but not the other (visual only?)
    - mine was not cleared (only visible for one player, not the other (who initially placed it) -- mine was also inert)
    - duel: initial body does not work (warmup does not kill/get killed and HOST cannot get any points) => general rule: AFTER WARMUP, RESPAWN EVERYONE in their spawn-hold capsule
    - duel: no highlights to click in final score screen (longest midair etc.)
    - arena: no stats up top and highlights did not work (but was after vote map switch on same map with different mode (edge case? at least that worked without loosing the joiner))
    - server side map switch did not take client with it (hangs on old map)

  x gameplay tuning:
    - impulse grenades flag drop leaves flag so close to player that it is instantly picked => maybe we can increase the impulse of it in general? => re-iterate on the impulse from damage formula and the base idea: if explosive has impulse to damage 1:1, then impulse has 2:1 -> maybe we go 3:1 (affects gren launcher etc. aswell) (name constant in plan for fast iterations in playtesting)
    - dash for light/med too weak -> maybe also weaken upwards FULL compensation of gravity loss (upwards dashes bring very little lift atm) => half the loss upwards, more percent push (let's do 60/70/80 percent as starting point + write the constants in the plan for fast tuning iterations when playtesting)
    - flag should get more dampening again (0.2 and 0.1 too low, but cancellation of plane is good -> do 0.8 in ground 0.4 in flight next (plus write in the plan where those constants are for playtest tuning fast iterations))

  x animation nits:
    - when close to someone fireing a railgun, the rail beam does extend also to the back
    - when reaching for flag sometimes the arm clips head (you look into it, but is also seen from 3d) -> animation shall lift the arm so it clears the head
    - hand rotation when grapping/leaving disc launcher while looking down rotates unnaturally (see screenshots screenshot_20261104_233310 (11, 12))