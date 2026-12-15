THIS IS NOT A BACKLOG ITEM BUT RATHER THE HUMAN SCRATCHPAD TO PERSIST FINDINGS/IDEAS PRE BACKLOG ITEM

RUNWAY
* alpha lane: finish backside leftovers, then visual fidelity leftovers; then new maps
* omega lane: homepage improvements?

* monday:
  * default hud bug (see screenshot)
  * generate A/B test for nvidia for near clipping

* tuesday:
  * contribution markdown
  * make repo public
  * 
  * map improvements t2_riverdance and add to the playtest pool
  * revamp map: cave -> 4 similar quarters mirrored, colored holes, round highway around, vision blockers around central arena, ball in middle crater (with flag for team-0 flag modes); interesting "outside highway" area -> correct scale houses?, rock gardens? becomes default ftdm map.
  * homepage improvements: about

* next playtest:
  * leaning while skiing (from input) and also while in-air from input rather than just speed.
  * chaingun sound: basedrum like, spin whir mechanical low rumble (current version still "annoying")
  * map improvements: skatepark (more details below, raise middle guard, fill edge holes) => most likely not in CW50 playtest
  * new maps (still needs better concept): closer quarters, icy_shore
  

features:
  * route editor in browser
  * bring map editor to configure page (like we did with info page)
  * investigate automation of map improvements now that we have examples
  * evaluate "server browser" option (every server registers at "some address", and every client queries that address for the servers => what do we technically need to add and what would be a low cost option to host that registration address "at home" for the playtest (just limited amount of time, one evening))
  * animations - add reload animations for all weapons; these do not need to involve the other hand but can also be "passive" like the one for the impaler variants.
  * wall attach and acceleration
    -> if you approach a wall and attach at low speeds, you gain speed through locomotion (steadied sideways by thrust, e-cost apply) until you are at ski speed
    - needs animation of running at a wall
    - needs thruster e-calculation

* later:
  * evaluate: how much work would an arm server (raspi/android) be? -- and: measure the performance the current server has first (does it do superfluous work?)
  * balance pass (maybe do that manually...):
    * move weapon damage profile (burst etc.) out of "production code" but rather have them as guidelines enforced in tests