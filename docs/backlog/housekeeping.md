more human-recorded issues than a plan base, but maybe we can cluster from here:

graphics:
* weapons:
  * arm throwing animations need to be redone (see below)
  * chain barrels to thick, maybe needs to adapt also bullet size (may be smaller but with still well visible trace)
  * bullets spawn in the middle between the barrels rather than at the top one
  * railgun needs to be larger than its beam, held all the time by arm! (idle position out of sight: slightly tilted up and behind the shoulder; selected slot position: in right shoulder firing position)
  * grapple hook shall be fired and drawn (also when attached) from fireing position
  * heavy weapon position shall also in idle be behind the left shoulder, slightly tilted up
* map:
  * outlines shall be the outlines of "combined" objects (so any structure touching shall be detected as "one" and only the edges of the combined shall get the outline, no "internal" seam, please)

refactor game state:
* the full gamestate shall be deducable from a full snapshots, i.e., dependencies shall be almost exclusively to this data struct
  * e.g. wrong: tutorial guide lives in main, shall be a module that only reads gamestate and then sends messages and adapts the spawn zones, equipment etc.
  * all hud information as well as all context for the keymapper shall be deducible from the game state (e.g., in which team is ego, => set color)

feature:
* arm kinematics shall be added
  * an arm with a base, up to 2 joints and an effector (i.e., with 3 rigid parts) shall be modelled kinematically correctly (with min and max joint rotation angles and speeds)
  * it shall be used for the arm animations of the large utility arm (and later of the smaller ones and/or other assets)
  * given base and end-effector position, a viable state shall be resolvable
  * given a start posture (position of all endpoints and joints) and a target position, a viable transition trajectory shall be resolvable
  * test use case: utility throwing arm, now with 3x 30cm instead of 2x 40cm, as follows:
    - idle position folded behind the back (e.g. in a triangle (base -> left down -> almost 180 degree turn to base position (just a bit raised, so no clipping) -> right down))
    - windup position above right shoulder as far back as possible
    - throwing end position at right shoulder weapon port
* grappling hook physics
  * tether goes right through objects
    -> shall instead correctly wrap around corners (max two, break at third point)
    -> i.e., in a case where there are three pillars, if you grapple the middle and pass them on the right side, you would be redirected by the right one (turns you in a circle around), but once the one on the left touches the rope, it is lost.
  * if no target was hit (hit ground or open space), this should be visibly clear
    * open space => grapple flies of, i.e., player end is cut and the whole role leaves your view (flies away)
    * ground => grapple has nothing to grap, is retraced, i.e., grapple's front end comes back to player.
* scoreboard:
  * add SCORE column to the right, dependent what comes here by game mode (tdm etc: -> kills, ctf: captures), there will be a more complicated function to calculate score later (E.g., factoring in damage done, high-speed grabs and returns ,...), but for now in tdm: 100 pts per Kill, 1 pt per 100 dmg, ctf: 1000 pts per capture, 100 per retrieve, 10 per Kill
  * non-ctf modes shall not have flag-related columns
* server administration via message system
  * chat system shall be enhanced to allow the user to set server flags (e.g., score limits) and change maps
  * messages need to be prepended by "/" for commands, these commands are not broadcast to other players but only read by server
  * test balloon map change:
    * writing "/map" let's the server list all names of the available maps as private message only to the sender
    * writing "/map arx" shall change the map to "arx_novena_ta" -> i.e., if the sub-string that is send is unique to one map, then it suffices, for maps with multiple versions (e.g., dangerous crossing), this would not work (here you'd need "crossing_t2", assuming there are no other maps ending in that); full name can be a valid first prototype, but the conveniece function should be easy enough to implement in the first plan directly. (on non-successfull substring, return all maps that match -> this gives us the plain map command without anything to return all maps for free)

* movement predictor
  * drawer that shows a players trajectory if they do not change their key pressed.
  * used for debugging, special mode "if player presses this button at that time" for scene viewer such that physics code can be evaluated (e.g., ego trajectory from different angles trying to stick to a wall)

* increase self-testing capabilities
  * target: issues that are now only testable/verifyable by a human and should be testable by an agent
  * idea: enable scene-viewer to capture dynamic scenes with any initial state and an input trajectory (commands over time) to enact any dynamic behavior (including multi-agent behavior, i.e., commands from multiple "connected" agents that also start at given initial states)
  * logical pre-requisite (deterministic recomputablity) should be given, if not, this identifies issues in the architecture that need to be tackled anyhow!

weapon pass
* loadout screen improvements
  * web-version shall be refined to resemble in-game loadout screen more.
  * esc-menu version (raw cfg viewer/editor) shall hint at loadout screen (N by default)
  * in-game loadout screen shall get a visual overhaul
    - two column layout, choose things left, see stats right
    - if you select the armor, you see the hitpoints, energy, mass, available weapon capacity... on the right
    - then you have the number of slots -> remember the slots are not bound to the weapon size
    - the counter on the right shows, e.g., 0/1 heavy weapons (for a heavy that did not select a heavy weapon in any slot)
    - the stats of the last selected weapon is shown below the armor stats on the right
    - arm defaults to "utility" and then has the grenade submenus, if it is de-selected there is a warning on the right that says: you cannot carry/return the flag without utility arm    
* weapons balance theoretical baselining (make sure the values in game represent roughly the following)
  * baseline for dps is the disc launcher (500 dmg light explosive disc damage)
  * weapons are always rated relatively to it.
  * weight dps (rough values in percent):
    - sa: 75%
    - small: 100%
    - medium: 125%
    - large: 150%
  * kind-of dps (rough values in percent):
    - explosive: 100%
    - direct-impact (e.g., shuriken version, soon to come): 133%
    - sustained damage (e.g., chainguns): 66%
    - alpha striker (e.g., shotgun): 50%
* add shuriken launcher (white-blue (i.e., very bright blue, almost white) disc that only does direct hit damage) in s/m/l
* add impaler (and explosive tip impaler), a new weapon type
  - has magazine size, i.e., can shoot n times rather rapidly, then needs to reload
  - add manual reload key "r" by default, to trigger this on non-empty magazine, empty or off-hand triggers automatic reload
  - projectiles are small arrows, take values from csv (numbers weapons)
  - visually, hints are also in the csv (public summary), crossbows can be approximated as long flat boxes, overhanging perpendicular to the main box
  - use red for ex-tip and white-red for direct-hit variant
* add shock payload to grenade, check if forced flag drop mechanic is implemented for kinetic, make sure shock and kinetic drop the flag on enemies, both differently, as described in the csv.
* fix the standing mine findings:
  - no friend or foe detection
  - arm after 3s (blink red once, beep once)
  - after being armed: once somebody comes into capture radius: blink red repeteadly, double beep once
  - the hover variant shall really hover in mid air. => throw as usual but grenade has no gravity affecting it (like disc) and slows down rapidly (huge air drag); stays mid air in its position (may have bounced of a surface/wall) and activates as described for "normal" mine
  - mine color is dark brown
  
findings:
* rail trail not visible on connected machine (should be highly visible and trail shall remain for the fully visible for 1.3s, then fade over the next 200ms)
* idle railgun held very high, position shall be behind the shoulder such that the tip of the rail is slightly above the shoulder (same z max as when held in fireing position aiming stright forward)
* rail shall get a dot and empty cirlce around it as crosshair
* chaingun bullet trace visibility is too low and still looks like a beadchain => maybe use an actual trail for rendering (e.g., cylinder, or narrow cone)
* flagstands are not accessible on all maps, make a pass over all maps and add accessible flagstands
* there is no "you got hit" marker/sound, add large semi-transparent red ring around crosshair (leaving central third of the screen untouched to not distract but be visible in peripheral vision)
* event window placement top y be only some percent below the bottom y of the score window, its bottom y still above the speedbar y top (for very small resolutions this will overlap by default, but the user can change. optimize for 1080p)
* event window kill messages shall color the weapon used in their respective color
* return trajectory of throwing arm (after the throw) looks implausible, make sure it is a valid animation. if possible, allow transitioning directly into the next throwing position (setting the target position and letting the algorithm get you the correct transition from any starting position?)