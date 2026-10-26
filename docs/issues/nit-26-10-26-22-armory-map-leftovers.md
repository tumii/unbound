# SW building and leaky pipe: leftovers from review and art critique

Area: maps/tutorial
Where: `maps/tutorial_source/gen_tutorial.py` (`leaky_pipe`, `booth_pads`, `sw_building`), `src/unbound/tutorial/map_test.cc`

- (a) Legibility (art critic): the 0.1 m amber booth pads sit in each floor's north corner and read only as slivers from the atrium, so a player there cannot tell which floor holds what; pipe gaps that face grey ground or buildings (the 6 o'clock gaps that drop a rider) read only as a shading change, and from outside a neighbour's open quarter seen through a gap looks like a hole; worse in the competitive flat-colour mode.
- (b) Each segment's centre z is rounded to whole millimetres on its own, so the ride axis steps at joints: +0.667 mm (an upward ledge for a rider sliding downhill) at joints 3, 6, 9, 12 and -0.333 mm elsewhere. Probably below what the physics catches; P-MAP-25 checks for a snag.
- (c) No test covers the S and W walls (added beyond the plan's criterion 2 to close the building).
- (d) Taste: the joint rings make the pipe read as loose segments; the building is a featureless 45 by 266 m block closing the southern view, with nothing outside marking the pipe as its entrance.

Done when each item is fixed or consciously dropped.
