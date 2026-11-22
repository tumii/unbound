# TA maps: flat box tops cut through sloped terrain as grey patches

Area: maps (classic import, TA)
Where: `maps/tools/ta_to_source.py` (`drop_low_patches`)

Flat voxel box tops break 0 to 1.5 m through sloped terrain and read as grey puddles with contour-shaped outlines (Arx near the sloped troughs, scattered across Drydock). Counted as boxes of at least 16 m² whose top lies above the lowest terrain under them and less than 1.5 m above the highest: Arx 1077, Drydock 1459, Katabatic 306, Raindance 144, DX 46. Many are legitimate base floors. `drop_low_patches` drops only whole groups of touching boxes that are all low, and almost every patch touches a taller box, so few go. The same rule drops freestanding low walls, kerbs and pads lower than 1.5 m, which may remove cover players remember.

Decide: drop low boxes that touch a group only at their sides with nothing resting on them, or recolour/sink them; and whether low freestanding cover should be kept. Done when open terrain shows no grey islands and remembered low cover stays.
