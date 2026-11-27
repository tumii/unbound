THIS IS NOT A BACKLOG ITEM BUT RATHER THE HUMAN SCRATCHPAD TO PERSIST FINDINGS/IDEAS PRE BACKLOG ITEM

* next:
  * pistol: secondary hand position supports the pistol hand, primary hand is straighter, further forward to make the wrist angle smaller (currently, they would brake the wrist of the person firing a weapon...), this will also enable the animation improvement below.
    -> same arm pose applies to all side-arms
  * side-arms: the joint needs to be reworked:
    -> metal bar can be modelled as ring (rectangle back, round front, elongated)penetrating the arm between Elle and Speiche on its back and the side-arms grip at almost its lowest farthest behind point with its front
    - for getting the gun, the hand is opened, the sidearm is rotated from its currently correct place on the lower arm bone into the open palm, hand then closes.
    - note that the side-arm holding positions will be adapted before to have a straighter wrist; I guess, however, that after gripping, the gun will still be tilted/snapped into position by the hand, which is fine
    - the stowaway animation has the same in reverse, straighten the gun, let the mechanism take it back, while reaching for another gun.
  * side arms: pistol will be split into light and heavy pistol.
    - light pistol gets the normal chaingun bullets (33 damage iirc) and gets full auto mode (dps kept in range by frequent reload)
    - heavy pistol gets the heavy bullets (55 now, can be raised to 66 damage per), but have a limited rate of fire (kept in same dps range) and only a 6 bullet magazine
    - modelling:
      - light pistol may get a bit smaller in all dimensions (except the grip, that stays) and gets a round muzzle, heavy pistol remains square
      - magazines: light pistol magazine becomes box within grip (a bit smaller but longer -> peaking out at the bottom for some cm); heavy pistol has a cylindrical magazine (size enough to hold 6 bullets (length wise and if they would lie in it) => like a classic revolver drum) that is swapped whole when reloading (cylinder is ejected to the right, left hand puts a new one into the square hole)
      - heavy bullet is a bit darker shade of light bullets, same speed, same size for now, just more punch.
  
  * pressing k during camera zoom out resets => once you have no body, k should only trigger the respawn
  * message if a loadout is not available (instead of the Loadout X selected => make text red, change to not selectable and give a second line with reason why (e.g., overall restriction of 1/3 of the team heavy, or due to global limit to X, which has the special case 0: light/medium/heavy suits disabled))
  * improve thruster animation:
    - thrusters point into the direction you are steering, independent on whether jet is pressed or not
    - jet starts fireing with 50ms delay, which is the time from idle thrusters to the fireing direction; when direction is changed while fireing, it is fine to see the sweep rather than an instant jump in direction.
  * hover-in-place jet:
    - key: jet + no direction means
    - target: try to hover in place
      => jets apply force to keep ego steady, energy consumption dependent on required acceleration
    - optically: when close to standstill point all jets outwards (shoulders to top left/right, waist to straight left/right, main thrusters: fan, feet: bottom left/right, for heavy: each foot bottom left/right)    

minor:
  * unbound tray logo: increase margin between U and shield border to double what it is now.
  * investigate: loading bar during loading: how much effort would it be to add one
  * raindance tX: green not brown!
  * all default spawn zones behind the flags are to be at least a third of the widths wide: max(current_width, map_width/3) and cover at least half the distance to the oob wall behind the base max(current_depth, distance_spawn_zone_front_to_rear_oob_grid / 2)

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