The 2d tutorial works. It is not finished but we shall start extending it with a minimal 3d part.
Compare the initial backlog/add-tutorial-map.md with the landed plan.
We are missing the 3d part.
First: key picker 
Second: Map extension -> half circle track back to starting zone.
The map extension can also only be mocked (very simple rolling hills, some walls to grind, some halfpipes, some checkpoints (zones, 3d cubes) to visit to proceed, e.g., to show the user reached a certain height), we will let a human design it in more detail, once the plan for the map-editor has landed.

Note that at the point when the real keys are set, the tutorial shall write a <given_name>.player.cfg, and input.cfg.
At this point, the uuid will be generated. 
Remove the uuid id from all editors (web-based and ingame), it will live hidden in the config (so it is still accessible, but only with a _bit_ of effort).
Set that new config as active then.

We will need a bit more size in general, so you will extend the 2d part (longer, steeper ramp, longer distance to jump) and add two rooms to the base before we meet the boss.
As a side bugfix, make sure the zones for the tasks are always complete slices (from x_start_zone_0 to x_start_zone_1) -> right now it is easily possible to, e.g., miss the roof checkpoint (when jetting over it and not landing on it)
Other side finding: boss still does not shoot his shotgun. The behavior changes (he throws the grenades), even takes out the shotgun, but never fires?
