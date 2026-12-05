THIS IS NOT A BACKLOG ITEM BUT RATHER THE HUMAN SCRATCHPAD TO PERSIST FINDINGS/IDEAS PRE BACKLOG ITEM

RUNWAY
* alpha lane: finish backside leftovers, vgs, then visual fidelity leftovers; then new maps
* omega lane: playtest findings, map fixes, versioning, homepage improvements?

* next:
  * playtest-12-02 findings!
  * tutorial:
    * start gun pistol->revolver
    * tutorial loadouts
      - add tutorial.loadouts.config (only 3, simple default simple L/M/H, rest LMHLMH with numbered names (Loadout4,...))
      - if players saves, they do by default on their player config => if they start with tutorial that's ther starting point, if they start with skip/vet option, they have the default default.loadouts.cfg , which is aimed at vets. 
    * leg B catch-wall height shall be doubled.
  * full vgs, with grid-based and role-based keys + scoring influence (needs timer implementation)
  * replay hash and kernel versioning shall be revamped to the format: YYCWA, where
    - YY last to digits of the year
    - CW calendar week
    - A letter counting up A-Z
    - hashes shall only be updated at the end of a plan series/feature branch, not for every in-between merge
  * raindance maps: green not brown!
  * map improvements: stalactite "capability" (stated for bottom side, to be point mirrored to top)
    - left curved ramp shall go from left part of back gangway and turn smoothly to the central plateu, no backwards gangway left anymore. the wall behind the curved ramp shall slope up raggedly, but not too steeply. the ground in front of it /on the inside of the curve is the typical rounded pits.
    - on the back wall, behind the bastion, there shall be a short (maybe 5m depth) wedge formed by the cave wall that points towards the flag (could be used to redirect oneself towards the flag from a sidewards motion.)
    - the central plateu may decrese in radius by 10 percent, adapt the number of stones accordingly. Also: there may be gaps between the stones that are traversable, randomize their distance and size a bit more, so they do not form the circle so perfectly -- should still be recognizable as a stone circle, but not as "perfect".
  * map improvements: stalactite, scale down
  * map improvements t2_riverdance
  * add riverdance_t2 and stalactite_L and stalactite_M to the playtest pool
  * revamp map: cave -> 4 similar quarters mirrored, colored holes, round highway around, vision blockers around central arena, ball in middle crater (with flag for team-0 flag modes); interesting "outside highway" area -> correct scale houses?, rock gardens?
  * ==== stretch targets for next playtest:
  * map improvements: skatepark (more details below, raise middle guard, fill edge holes) => most likely not in CW50 playtest
  * investigate automation of map improvements now that we have examples
  * hype trailers from generated recordings => video, all by ai (large plan, do sunday, we need results by monday)
  * new map (still needs better concept): closer quarters
  

features:
  * evaluate "server browser" option (every server registers at "some address", and every client queries that address for the servers => what do we technically need to add and what would be a low cost option to host that registration address "at home" for the playtest (just limited amount of time, one evening))
  * animations - add reload animations for all weapons; these do not need to involve the other hand but can also be "passive" like the one for the impaler variants.
  * wall attach and acceleration
    -> if you approach a wall and attach at low speeds, you gain speed through locomotion (steadied sideways by thrust, e-cost apply) until you are at ski speed
    - needs animation of running at a wall
    - needs thruster e-calculation

* later:
  * generate A/B test for nvidia for near clipping
  * evaluate: how much work would an arm server (raspi/android) be? -- and: measure the performance the current server has first (does it do superfluous work?)
  * balance pass (maybe do that manually...):
    * move weapon damage profile (burst etc.) out of "production code" but rather have them as guidelines enforced in tests