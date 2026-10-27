# SW building and leaky pipe: leftovers from review and art critique

Area: maps/tutorial
Where: `maps/tutorial_source/gen_tutorial.py` (`leaky_pipe`, `booth_pads`, `sw_building`), `src/unbound/tutorial/map_test.cc`

- (a) Legibility (art critic): the suit booth at each strip floor's west end looks like the weapon pads (labels belong to the sign plans); pipe gaps that face grey ground or buildings (the 6 o'clock gaps that drop a rider) read only as a shading change, and from outside a neighbour's open quarter seen through a gap looks like a hole; worse in the competitive flat-colour mode.
- (b) Each segment's centre z is rounded to whole millimetres on its own, so the ride axis steps at joints: +0.667 mm (an upward ledge for a rider sliding downhill) at joints 3, 6, 9, 12 and -0.333 mm elsewhere. Probably below what the physics catches; P-MAP-25 checks for a snag.
- (c) No test covers the S and W walls (added beyond the plan's criterion 2 to close the building).
- (d) Taste: the joint rings make the pipe read as loose segments; the building is a featureless 45 by 266 m block closing the southern view, with nothing outside marking the pipe as its entrance.

Done when each item is fixed or consciously dropped.
- (e) Pipe opening: the square 7 x 8 m east-wall opening is larger than the round 6.6 m pipe, so the night sky shows above the pipe and at the corners, and a 2 x 1 m wedge opens to the outside between the top floor's south edge and the pipe (too small for a suit).
- (f) Strip floors: the pale grid on the teal front faces shimmers (moire) at 90 m and more; the teal sits near the core faction's cyan; the top floor's west half (about 32 m) is bare ledge.
- (g) Tests: the case of a booth turning live at the k_armory -> k_booths phase change with the ego already on it lost its only test (no pad lies in `top_floor` any more); `map_test.cc` restates -269, 5.0, -270 and 87000 instead of reading them from the baked map; the `zones()` docstring runs past 100 columns.
