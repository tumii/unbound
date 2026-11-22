# TA arc banding: slivers on sloped troughs, oblique cylinders cut whole footprints, core bore in corvette caps

Area: maps (classic import, TA)
Where: `maps/tools/ta_to_source.py` (`_arc_band`, `CYLINDER_CORE_M`)

- (a) On a sloped trough the band's lower edge uses the axis height at the low end of each piece's range along the axis, so an 84 m piece under slope 0.065 is cut up to 5.5 m below the ride surface at its high end. That leaves 23 boxes under 0.3 m thick on Arx and a gap of up to about 0.5 m under the shell, all hidden inside the trough shell.
- (b) Footprints are split only for axis-parallel arcs. Both Drydock cylinders are oblique (about 16.9°), so a box crossing under one is cut over its whole footprint (23 boxes end on a band edge, overhang up to 3.1 m). Negligible in the shipped data.
- (c) The 1 m inner core (`CYLINDER_CORE_M`) shows as a round bore about 2 m across at the centre of each corvette end cap.

Done when sloped and oblique pieces are split along the axis and the cylinder core is closed or hidden.
