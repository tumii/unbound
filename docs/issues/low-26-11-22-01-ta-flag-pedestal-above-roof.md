# TA flag pedestals stand 0.32 m above the roof under them

Area: maps (classic import, TA)
Where: `maps/tools/ta_to_source.py` (`_convert`, the `flag_objectives_and_pedestals` call)

On `ta_arx_novena` both flag pedestals span z 48.32 to 49.32 m. The voxel roof box under each flag tops out at 48.00 m, because `clear_flags` cuts the roof to flag - 1.32 m and the box snaps down to the 2 m lattice. The pedestal is drawn at flag - 1 m. The result is a 0.32 m gap under the pedestal, too small to see at 720p but a floating box in the data.

Done when a pedestal reaches down to the top of the box under it (or the roof is cut to the pedestal's bottom) and no TA map has a floating pedestal.
