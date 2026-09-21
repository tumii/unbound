* weapons
  * rail trail not visible on connected machine (should be highly visible and trail shall remain for the fully visible for 1.3s, then fade over the next 200ms)
  * idle railgun held very high, position shall be behind the shoulder such that the tip of the rail is slightly above the shoulder (same z max as when held in fireing position aiming straight forward)
  * rail shall get a dot and empty circle around it as crosshair
  * chaingun bullet trace visibility is too low and still looks like a beadchain => maybe use an actual trail for rendering (e.g., cylinder, or narrow cone)
  * Overcharged state (w/ visu) => no e regen, No arm usage for 1s
  * Decision regarding the mine nearest issues from the last series: if the placer remains nearest, another agent flies by without coming closer => no detonation. Note that nearest agent shall not be determined to the agents mid, but to its closest point
  • Bugfix flag physics:
    • friction seems really low, flag should not have any bounce, but rather stick the landing (at some point er might animate/model the flight better and have it stuck in an angle etc., but not now), though an explosion can unearth it, lift it and move it
    • mass seems low, too (easy to shoot it very far away with chain gun even)
    • throwing distance also seems rather far: check if t is modelled correctly like 10kg, work high wind resistance (should not fly as far as a grenade ..)
    • model flag with mass and air drag (carrier gets this added! (Model as force dependent on movement acted by flag on carrier to not interfere with suit itself))
* minimap:
  * change light's symbol to dot (from triangle)
  * scale symbol to be at least the size of an `em` (lower case letter, readable) and at maximum the actual occupancy of the ego capsule (ego radius on minimap scale)
* event window
  * event window placement top y be only some percent below the bottom y of the score window, its bottom y still above the speedbar y top (for very small resolutions this will overlap by default, but the user can change. optimize for 1080p)
  * event window kill messages shall color the weapon used in their respective color
  * event message missing: N dropped the flag
  * event message coloring: always just write flag (not enemy,...), but color the flag in the team color

* Add an overcharged state
  * visualization external: blinking yellow like imminent shield regen, but other color
  * visualization hud: energy bar and arm slot blining yellow overlay
  * effect: for 1 second: no energy regen, No arm usage
  * triggered by: shocking weapon (grenade, shock melee weapon) and also by DASHING
  * this allows for a re-balance of the dashing to be more powerful => impulse shall be as much as 1s of jetting would have achieved, but instant

* there is no "you got hit" marker/sound, add large semi-transparent red ring around crosshair (leaving central third of the screen untouched to not distract but be visible in peripheral vision)