# Wedge columns lose solid above the slope; covered-wedge rule is all or nothing

Area: maps (classic import)
Where: `maps/tools/interior_slopes.py` (`walkable_wedges` W8, `interior_shapes` covered-wedge loop)

- (a) A wedge is accepted with up to 5 % of its out-points solid, and boxes may not enter its column, so real solid above the slope inside the column is lost. Measured at a 0.1 m sweep: `int_bbunkd` loses an 0.8 x 0.8 m patch rising up to 0.9 m above the slope at one ramp end (a notch in a wall end or parapet), `int_bmisc3` a 0.2 m x 6 m lip 0.1 to 0.2 m above the slope.
- (b) A wedge with any box over its footprint (box bottom below the slope top + 0.25 m) is removed whole, even when the box covers only a corner, so that slope stays stairs.

Done when solid above a slope inside a column is kept (e.g. boxes allowed above the slope plane in the column) and partly covered wedges are cut instead of removed; P-MAP-76 step 4 notes where it shows.
