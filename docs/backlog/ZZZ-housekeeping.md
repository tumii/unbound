THIS IS NOT A BACKLOG ITEM BUT RATHER THE HUMAN SCRATCHPAD TO PERSIST FINDINGS/IDEAS PRE BACKLOG ITEM

RUNWAY
* alpha lane: finish backside leftovers, then visual fidelity leftovers; then new maps
* omega lane: map fixes, versioning, homepage improvements?

* next:
* replay hash and kernel versioning shall be revamped to the format: YYCWA, where
  - YY last to digits of the year
  - CW calendar week
  - A letter counting up A-Z
  - hashes shall only be updated at the end of a plan series/feature branch, not for every in-between merge
  * raindance maps: green not brown!
  * map improvements t2_riverdance
  * investigate automation of map improvements now that we have examples
  * hype trailers from generated recordings => video, all by ai (large plan, do sunday, we need results by monday)
  * new map (still needs better concept): closer quarters
  * revamp map: cave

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