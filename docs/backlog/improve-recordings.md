* Projectiles in recordings seem to spawn far of the observer (seen from a client replay, spectating another body) => back propagate the projectiles so they spawn directly at the muzzle. It is fine if this requires and extra "enrichment" run for recordings. A feature to enrich replays was planned anyway, for instance to enrich a low server-side recording with a high local one, so that the inputs of the players are as truthful as it gets.
* when spectating from a players perspective, draw that players hud information (should be easily reconstructible from live data, worst case: done via the enrichment run)
* the "spectating" line is mostly in the way => move it to top of the screen, left of the scoreboard, between where a minimap would be (once the ego hud is drawn) and the score
* increase camera control: 
  * mouse left click: next target, shift left click: last target
  * mouse right click: switch perspective (1st, 3rd, 3rd, 3rd, orbit cam (free look with mouse), 1st again; shift reverses the direction)
  * pressing a direction key (left, right forward, backwards, up/jump, down/ski) changes the camera to free moving from the current location, left click next then slerps into the just left target
  * replay speed: q: slower, e: faster, x: pause, z: 100%
  * r: remove hud, reenable hud (for cinematic shots/moments)