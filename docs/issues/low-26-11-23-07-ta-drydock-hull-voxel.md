# Decide: Drydock's central hull stays a stepped voxel shell

Area: maps (classic import, TA)
Where: `maps/tools/ta_to_source.py` (routing)

`ta_drydock`'s long central ship hull is still entirely stair-stepped after the shape fit (`generated/sv/classic-ta-shape-fit/dd_overview`). The routing sends short hull clusters to the fit; this hull is not one. Decide whether the hull should be fitted, or stays voxel on purpose.

Done when the developer decides; a fit then needs a plan.
