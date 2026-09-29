* grenade slot recovery shall persist over respawns (to circumvent rail-cheese => fireing 5 times, respawn, fire 5 times,... or fast deployable replacements)
* flag physics improved BUT, when hit mid-air, it pretty much always is catapulted DOWN rather than away from the hit/explosion => is there an artifact due to the multiple hit zones, or in general?
* looking straight down glitches (directions seem unclear)
* looking slightly down while moving uphill also gives stutter of viewmodel -> maybe add some slerp to smoothen things out?
* easy balance fixes: grenade based weapons (thumper, launchers) are currently rated wrongly, their impulse factors into the dps. make sure the dps of these weapons is HALF as much as the default in their category (i.e., grenlauncher L has half the dps of disc l, etc) => this should lead to drastically reduced fire intervals
* weapon swap time to sidearm shall be roughly 10% of every other swap time (i.e., right now that is 2 ticks rather than 15)
* overcharge ring and hurt ring shall not overlap, use current same radius times 110% as border, hurt radius radiates only out, overcharge only in. overcharge opacity 10% less than currently, directional part in hurt ring shall be more prominent than currently; you may increase the radius of that (i.e., it shall radiate out further than the rest of the hurt ring)
* take collision performance test out of the default unit tests, add it as smoke test category and run only separately once all unit tests ran green.
* generate me the current dependency diagram after you checked that all bazel-edges are actually backed by headers that are actually used.
* when grabbing the flag, always swing round the closer side to the back rather than moving the pole through the ego model