# TTK walk's cut-off is not a bound once a reduction is above 0

Area: kinematics, info page
Where: `unbound/game/weapon_ttk.cpp` `timeToKill`, `pattern_ttk` in `src/unbound/serve/info_page/make_info_page.py`

Both walks stop at `shotTick(hitsToKill) + impact_delay + blast_delay`. With a reduction above 0 that does not bound the kill: on a magazine schedule the timed order can put more impacts into the shield than the untimed `hitsToKill` walk, and later shots sit past the next reload. Traced by hand, not run: shot ticks 0..59 and 1000, 1 pellet, impact 11, blast 10, delay 30, reduction 10, shield 960, armor 13 gives `hitsToKill` 59 and a deadline of tick 89; the timed walk leaves armor untouched there and returns none, while the true kill is on tick 1012. Past the deadline only trailing blasts remain, so a kill found there can also land on a late tick. `check_graph_data` treats a none pair as consistent, so it fails silently; the viewer's `killTick` walks its whole horizon and would show a marker the table does not.

It needs a blast at or below the reduction with an impact above it, on a large magazine. At reductions 1/2/4 no row has that shape (smallest non-zero blast 38, on the shock grenades and mines; 150 among the page rows), and `timeToKill` returns a kill for every slot row and suit, so the issue is latent until a row changes shape.

Done when the walks run until armor reaches 0 or no remaining instance can demand armor, with a test on such a schedule.
