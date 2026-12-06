# The stalactite ramp's foot and back-slope edges stair-step on the 1 m grid

Area: maps
Where: `maps/ubd_stalactite_source/gen_stalactite.py` (ramp arrival at the -150° gate, back slope)

The ramp now arrives at the plateau at an angle to the 1 m terrain grid, and where its side slopes meet the plateau floor just inside the ramp gate the outline is stair-stepped (`generated/sv/stalactite-improvements/gate_ramp_1080/`, about x 640-830 and 1180-1250, y 590-650); on main that spot was a smooth curve. Smaller teeth run where the back slope meets the vertical cave wall and along the top edge of the ramp's inner side (`ramp_turn/`, about x 180-240 y 195-240, and x 940-1050 y 455-470). Related to ISSUE 26-11-30-18 (bowl crest sawtooth). At 720p it reads as a slightly ragged edge.
Done when these edges read as rock or a smooth curve at 1080p, not grid steps.
The bowl ridges show the same fine sawtooth on `ubd_stalactite_s` (`generated/sv/stalactite-small/r1x/s_bowls_field`, `s_bowls_bulge`).
