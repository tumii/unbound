  * spinup
    * hud re-design: spinning up shall look as follows (apply also to arm priming a throw etc.) grayed out overlay over selected weapon, when fire is held (throw is charged), the overlay clears from left to right (inverse from the current charge overlay). chaingun now behaves like other weapons reload-wise (quickly back and forth of yellow bar, but that is accepted)
    * spinup for rail/grapple/arm slot weapons: weapon deployment takes 0.5s (animation from idle to ready position)
     => decouple that from the stow away animation of the other weapon, that shall work as normal.
     => apply same for faster side-arm draw: stowing the actual weapon is played with normal speed, just the side-arm hand let's go of the weapon "immediately" and does the quick weapon setup.

  * revisit spawning loop and ensure:
    * if player has no team (e.g., joins), always go to M screen (map/team select)
    * once player chose a team and a spawn position (improve direction drawer to show an arrow rather than a row of spheres), that one is locked in and he does not return to this screen if not pressing M (or F1 or F2)
    * if a player dies and has killcam enabled, his last max(0,min(2s, time-to-spawn minus 1s)) are shown. If he had a killer, from that persons 1st person; if he k-ed out slowly zoom out to the orbital view; if he cratered (no killer, e.g. fall damage), show the last (same time as above) from his perspective and after, from looking at that place on the ground, slowly zoom out to the orbital view
    * while player is dead he always has the prompt to press K for respawn or M for spawn select (take keys from config and style them as keys, obviously), it has a respawn timer ticking down.
    * if the player uses the killcam to rewind, rewatch his position, the k/m dialog blinks.
    * return from killcam to 3d view is by any button that is not bound by spectator hud
    * return from killcam to 3d view by keys other than k and m is blocked for min(1s, time-to-respawn-1s); i.e., not on a 1s respawn timer, 1s for 2s respawn and upwards.
    * You may close M screen with M if a spawn position is selected, you are then waiting in the spawn capsule if you are dead (or return to the body if alive). If no spawn position is selected, any attempt to exit prompt the select a spawn position dialog and the viable spawn zones to blink.
    * ESC also closes M if you have a viable spawn position selected.
    * When in spawn hold, any key (except menu keys) release you. this selection is latched, so once you pressed something, you are not held in place. This is only a measure to protect people browsing they kill cam or the menus while dead.

  * leaning of the new skiing when attached is in the false direction, the board shall be at the wall, not the body.

  * chaingun L has no laser interaction -> add

  * revisit fall damage -> speed loss if often so high that the damage is prohibitive, re-formulate the speed conservation on non-perfect landings (its fine to crater at straight landings, not not at shallow angles. Better not have the 15 kph buffer, but have a function that is nonlinear in angle, punishing primarily really bad angles but that is else bandaid-free)
  
  * change dashes for all classes to the proportion of the heavy (i.e., one strong dash; the regen should make the light keep more small dashes over the heavies fewer stronger ones)