THIS IS NOT A BACKLOG ITEM BUT RATHER THE HUMAN SCRATCHPAD TO PERSIST FINDINGS/IDEAS PRE BACKLOG ITEM

* minor: 
  * maps should be automatically copyied to bazel-bin/maps on building `//...` (cp -f bazel-bin/maps/*.fpsmap maps/ ?)
  * spawn zones are too bright -> see if we can merge the gray-scale heightmap/buildings with the overlay, it totally overwrites them, see (screenshot_20261116_083516.png)
  * rabbit hole
    * screenshot_20261116_083310.png should be round, has cuts to the sides
    * screenshot_20261116_083321.png has clipping issue on ground in front of the tunnel AND cuts straight down rather than having an oval entry => this must be possible

* leftovers:
  - Renaming explosive_damage to a yield name. It touches a header about 900 targets depend on, so it should be its own small plan with the cheaper low coder/reviewer pair.
  - Your deviation file for the impulse payload.
  - The open question of how far a concussion drops the flag.
  * go through all in-game menus and reorder/hide etc.
    - QUIT must stay on top, SAVE can go (every tab has its save, nag on quit with unsaved changes)
    - can we have tabs (not infinity scroll?)
    - note the options that need a restart rather than all live options (consider live as default, check if any is not live that easily could be)
  * Buckler decision (issue 26-11-14-10): with the light suit, the fist, projector and pistol sit outside the new shell. At +60° look-up the projector shows as a second floating dome. Options:
    - accept it as is;
    - make the projector read as the shell's source;
    - soften the cut seam.

* features:
  * evaluate "server browser" option (every server registers at "some address", and every client queries that address for the servers => what do we technically need to add and what would be a low cost option to host that registration address "at home" for the playtest (just limited amount of time, one evening))
  * animations - add reload animations for all weapons; these do not need to involve the other hand but can also be "passive" like the one for the impaler variants.
  * wall attach and acceleration
    -> if you approach a wall and attach at low speeds, you gain speed through locomotion (steadied sideways by thrust, e-cost apply) until you are at ski speed
    - needs animation of running at a wall
    - needs thruster e-calculation

* later:
  * generate A/B test for nvidia for near clipping
  * evaluate: how much work would an arm server (raspi/android) be? -- and: measure the performance the current server has first (does it do superfluous work?)
  * evaluate: how to release for linux (without building there) in the best way (as portable as possible)
  * map pass:
  * flagstands are not accessible on all maps, make a pass over all maps and add accessible flagstands
  * buildings on classic maps? at least try to match the outlines
  * balance pass (maybe do that manually...):
    * move weapon damage profile (burst etc.) out of "production code" but rather have them as guidelines enforced in tests