more human-recorded issues than a plan base, but maybe we can cluster from here:

* grappling hook physics
  * TODO: consolidate status quo and then get generate a plan
  * tether goes right through objects
    -> shall instead correctly wrap around corners (max two, break at third point)
    -> i.e., in a case where there are three pillars, if you grapple the middle and pass them on the right side, you would be redirected by the right one (turns you in a circle around), but once the one on the left touches the rope, it is lost.
  * if no target was hit (hit ground or open space), this should be visibly clear
    * open space => grapple flies of, i.e., player end is cut and the whole role leaves your view (flies away)
    * ground => grapple has nothing to grap, is retraced, i.e., grapple's front end comes back to player.
  * feature: grappling hook: model physically correctly like a rubber band that can stretch to a maximum length and excerts a force to the suit attached (assume structures have infinite weight and are not moveable by it); other objects (suits, the flag) have correct Kino dynamic behavior, factoring in the weights and speeds of the involved objects and the acceleration towards each other as well as the hard constraints of the maximum length. I.e., attaching to a fix point while moving past it will lead to a circular turn with radius = max length, two moving bodies will circle each other etc. Hooks is assumed to excert it's force to the center of the player capsule (approximated center of mass) - the attachment point at the end of the arm (top right shoulder slot) is purely visual.

* feature: movement predictor
  * drawer that shows a players trajectory if they do not change their key pressed.
  * used for debugging, special mode "if player presses this button at that time" for scene viewer such that physics code can be evaluated (e.g., ego trajectory from different angles trying to stick to a wall)

* map pass:
  * flagstands are not accessible on all maps, make a pass over all maps and add accessible flagstands
  * buildings on classic maps? at least try to match the outlines

* balance pass (maybe do that manually...):
  * weapon rating shall factor in splash vs non-splash and knockback. Currently, gren launchers have full dps of disc with larger and more powerful blast => OP
  * decide whether direct hit variant shall have higher rof or higher d per hit
  * increase melee range to (playtest this...) 2m (may scale with suite size?)

* extend server chat commands
  * \mode <tdm/ctf/...> -> sets game mode
  * \restart -> restarts the map and stats
  * \bot spawn <team-number> <amount> <optional: l m h <- if not given, rotate through the three as before>
  * \kick <unique substring of playername> -> disconnects player
  * \spec <unique substring of playername> -> moves player to spec
  * \team <team-number X> <unique substring of playername> -> move player to team X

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
* flag has too much air-resistance/drag, shall be reduced by 20%
* greens of rail and mortar could be a bit more differentiatable, consider mixing some blue into the bright green
* dash feels fine for the armors (will need more playtesting, but best balance yet), BUT: the upwards momentum seems not to incorporate gravity -> you gain much more by dashing upwards than you _should_ (at least from gut feeling) -> consider the amount of momentum gain against the "realistic" momentum gain if you would have jetted into that direction for that amount of energy, something seems off...
* loadout menu (N) shall be closable/exitable with Esc, too.
* loadout menu shall give tooltips for all the selected weapons (will lead to scrolling in low resolutions for heavy armor, accepted) and show a diff view while hovering over weapon in slot/in selection menu
* server-side shall be able to disable 2d view or ENFORCE 2d view (at a fixed or variable (slice-wars) axis)
* BUGs from real 2 player network over internet:
  * joiner cannot change arm-slot weapons, always has default bouncy explosives
  * mouse lost after map change on map selection (did also happen locally at some point)
* projectiles that are hit sometimes get stuck in place (easily reproducible with ball launcher and protector, but happened online with mortar getting stuck mid-air when hit by ex-tip projectile)

* mini features:
  * extend time in ctf for N minutes if draw at the end (if N = 0, don't extend; during extension, first cap decides; if -1 extend until one has won)
  * crosshairs for all bullet types
    * gren launcher/thumper need longer trail down
    * mortar is similar to gren, but larger still
    * shuriken are similar to disc but with a 2x2 pixel dot in the middle
    * impaler is like disc but vertical , non-ex-tip has a vertical line in the middle
  * add aiming help for grapple:
    * while charging, draw a transparent orb around the player with the grapple's range, indicate hit position with little grapple-colored orb which accounts for ego speed and grapple drop
  

* animations (after remodel)
  * add reload animation for weapons 
  * add arms holding non-in-hand weapons (at back and when forward, in addition to real hands)

