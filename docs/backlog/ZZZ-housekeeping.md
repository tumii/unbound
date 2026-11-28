THIS IS NOT A BACKLOG ITEM BUT RATHER THE HUMAN SCRATCHPAD TO PERSIST FINDINGS/IDEAS PRE BACKLOG ITEM

RUNWAY
* alpha lane: do sidearm, then finish backside leftovers, hover+thruster animations, then visual fidelity leftovers; finally: TRAILER stuff; then new maps
* omega lane: misc playtest findings, map fixes, map renames, versioning, copyright header (then prep playtest01 should be done/removed), homepage improvements?

* next:
  * pressing k during camera zoom out resets => once you have no body, k should only trigger the respawn
  * message if a loadout is not available (instead of the Loadout X selected => make text red, change to not selectable and give a second line with reason why (e.g., overall restriction of 1/3 of the team heavy, or due to global limit to X, which has the special case 0: light/medium/heavy suits disabled))
  * unbound tray logo: increase margin between U and shield border to double what it is now.
  * investigate: loading bar during loading: how much effort would it be to add one
  * add copyright header to all files (/// (c) copyright 2026 Benjamin `tumi` Heinrich. All rights reserved.) and a `LICENSE.md` at the repo root that clarifies non-commercial re-use as okay if kudos are given. You will know the right license for that.
* replay hash and kernel versioning shall be revamped to the format: YYCWA, where
  - YY last to digits of the year
  - CW calendar week
  - A letter counting up A-Z
  - hashes shall only be updated at the end of a plan series/feature branch, not for every in-between merge
  * raindance maps: green not brown!
  * all default spawn zones behind the flags are to be at least a third of the widths wide: max(current_width, map_width/3) and cover at least half the distance to the oob wall behind the base max(current_depth, distance_spawn_zone_front_to_rear_oob_grid / 2)
  * map improvements for arx, part 2
  * map improvements kata_t2, t2_riverdance
  * investigate automation of map improvements now that we have examples
  * stop pruning map string, the overlap to the event feed is minimal
  * new map: stalactite *(add sketch photo)
  * logo animation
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