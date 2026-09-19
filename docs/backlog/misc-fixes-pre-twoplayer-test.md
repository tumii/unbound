graphics:
* weapons:
  * arm throwing animations need to be redone (see below)
  * chain barrels to thick, maybe needs to adapt also bullet size (may be smaller but with still well visible trace)
  * bullets spawn in the middle between the barrels rather than at the top one
  * railgun needs to be larger than its beam, held all the time by arm! (idle position out of sight: slightly tilted up and behind the shoulder; selected slot position: in right shoulder firing position)
  * grapple hook shall be fired and drawn (also when attached) from fireing position
  * heavy weapon position shall also in idle be behind the left shoulder, slightly tilted up
  * flag shall take less screen space (5% when looking straight, more when looking up, less when looking down (position shall not depend on ego view direction)), it is also acceptable that it leaves the view field while charging the throw.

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
* scoreboard/hud:
  * add SCORE column to the right, dependent what comes here by game mode (tdm etc: -> kills, ctf: captures), there will be a more complicated function to calculate score later (E.g., factoring in damage done, high-speed grabs and returns ,...), but for now in tdm: 100 pts per Kill, 1 pt per 100 dmg, ctf: 1000 pts per capture, 100 per retrieve, 10 per Kill
  * non-ctf modes shall not have flag-related columns
  * in event messages: color the player name in the players primary color (even on team colored messages, that is why there is more text than just the player name)
  * add an event log, on the right side (mirror to chat log) that holds messages of the kind "X grabbed the TEAM flag with N km/h", "Y killed X with WEAPON", "Z k-ed out" etc.
* server administration via message system
  * chat system shall be enhanced to allow the user to set server flags (e.g., score limits) and change maps
  * messages need to be prepended by "/" for commands, these commands are not broadcast to other players but only read by server
  * test balloon map change:
    * writing "/map" let's the server list all names of the available maps as private message only to the sender
    * writing "/map arx" shall change the map to "arx_novena_ta" -> i.e., if the sub-string that is send is unique to one map, then it suffices, for maps with multiple versions (e.g., dangerous crossing), this would not work (here you'd need "crossing_t2", assuming there are no other maps ending in that); full name can be a valid first prototype, but the conveniece function should be easy enough to implement in the first plan directly. (on non-successfull substring, return all maps that match -> this gives us the plain map command without anything to return all maps for free)
* map:
  * outlines shall be the outlines of "combined" objects (so any structure touching shall be detected as "one" and only the edges of the combined shall get the outline, no "internal" seam, please)