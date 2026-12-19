# No visible fire before the kill in the advent 19 on-flag scene

Area: presentation (render)
Where: `tools/capture/advent/19/roles.sh` scene `r_onflag` (Bastion's chaingun rounds seen along the view axis)

In the `r_onflag` capture Bastion fires his chaingun from recording ms 1750, but no tracer shows until about 2150 ms, after Vex has died at about 2050 ms. The only cue is a ground glow, so the kill reads as Vex dying on his own, followed by a shot. Possible causes: rounds fired along the view axis are foreshortened to nothing, or the chaingun spins up first. Done when a first-person capture of a chaingun kill shows rounds reaching the target before it dies.
