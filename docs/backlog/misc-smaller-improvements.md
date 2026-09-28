
* extend time in ctf for N minutes if draw at the end (if N = 0, don't extend; during extension, first cap decides; if -1 extend until one has won)

* crosshairs for all bullet types
    * gren launcher/thumper need longer trail down
    * mortar is similar to gren, but larger still
    * shuriken are similar to disc but with a 2x2 pixel dot in the middle
    * impaler is like disc but vertical , non-ex-tip has a vertical line in the middle

* add marker turret (deployable with laser, marking the closest enemy and thus providing prediction for all teammates), range 100m, one target at a time, physical tower limits apply for turning, line of sight must be given.

* improve skiing visualization:
    * for omni-skiing: shall be a dish, centered between the models feet, round, maybe twice the models radius and maybe 20cm high; modelled as lowest cut of a ball shape
    * for directional skiing -> use ellipsis with similar parameters, where the longer axis is in skiing direction (radius maybe 3x model radius) and the shorter axis is exactly model-capsules radius.

* add aiming help for grapple:
    * while charging, draw a transparent orb around the player with the grapple's range, indicate hit position with little grapple-colored orb which accounts for ego speed and grapple drop

* third-person view improvements:
    * change default position to be closer, but still centrally overhead; main issue today is that the ego model blocks the view in this very z-axis-dynamic game
    * add two additional 3rd person view ports, defaulting to over the left and right shoulder with ego slightly to the side. These shall be configurable in the menu and all 3 shall be en-able-able. The key press shall then toggle between the up-to-3 and first person. Add additional keys for switch to first person view and switches to the 3 3rd person views, but they are not set by default.