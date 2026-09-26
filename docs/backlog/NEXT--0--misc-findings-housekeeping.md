playtest findings:
* tutorial:
  * still does not switch to pistol when equipped first
  * boss shotgun does still not draw pellets (at least not if within somewhat close distance) -> it is fired (even forwards, where it should not), but cannot be seen (starting point is the issue -> I guess the shot is fired and not drawn since the bullets already all have stopped existing at render time => maybe solvable with longer trail existance and check that all events where actually drawn that should?)
  * parcour still REALLY bad => human pass shall follow pretty please.
* hud
  * event messages: the announcer message still reads enemy flag rather than <colored>flag</colored>
  * fov indicator: slighly tint the space between the bars (fade from ego to max range, bars may also fade to be less invasive, but shall still be much much more visible than the tint)
  * grapple pips are grenade-colored, not grapple-colored
  * add white dashed vertical line to energy bar for minimum energy needed to dash (or multiple lines if multiple dashes are possible with the current settings)
  * bug: there is an empty dark square below the score box?
  * pistol kills read "chaingun" -> investigate if the weapon or bullet is queried and fix throughout.
* map edge detonates projectiles => shall move on for a short while, no need to render explosion etc. just let them fade out
* grapple never returns to idle position (like rail), should only come forward while charging (TODO after 3d remodeling)
* bullet trails shall be thicker/more visible, right now they are very thin (inconsistent thin in 2d)
* flag has too much air-resistance/drag, shall be reduced by 20% <- that was pre-refactor
=> now is a projectile and flies much too far, esp. unearthing leads to catapulting it rather than nudging it. reduce mass to 10kg again for better throw and overall "realism" of sim values.
=> we might need the "10%" rule after all for the impulse transmitted
=> the bug with the projectile being stuck mid-air also now happens to the flag, we need to fix this in the projectile collision code
=> also: I had discs ricchochet from the flag rather than exploding? should not happen
=> finally, hit zone seems too small, may be increased to a cylinder where the whole model fits into, or better a two-part collision shape: flag above as rectangle and pole additionally below as cylinder!
* greens of rail and mortar could be a bit more differentiatable, consider mixing some blue into the bright green
* dash feels fine for the armors (will need more playtesting, but best balance yet), BUT: the upwards momentum seems not to incorporate gravity -> you gain much more by dashing upwards than you _should_ (at least from gut feeling) -> consider the amount of momentum gain against the "realistic" momentum gain if you would have jetted into that direction for that amount of energy, something seems off...
* loadout menu (N) shall be closable/exitable with Esc, too.
* loadout menu shall give tooltips for all the selected weapons (will lead to scrolling in low resolutions for heavy armor, accepted) and show a diff view while hovering over weapon in slot/in selection menu
* server-side shall be able to disable 2d view or ENFORCE 2d view (at a fixed or variable (slice-wars) axis)
* BUGs from real 2 player network over internet:
  * joiner cannot change arm-slot weapons, always has default bouncy explosives
  * mouse lost after map change on map selection (did also happen locally at some point)
* projectiles that are hit sometimes get stuck in place (easily reproducible with ball launcher and protector, but happened online with mortar getting stuck mid-air when hit by ex-tip projectile)
