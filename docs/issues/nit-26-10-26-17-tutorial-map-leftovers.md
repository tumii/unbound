# Tutorial map: leftovers from review and art critique

Area: maps/tutorial
Where: `maps/tutorial_source/gen_tutorial.py`, `src/unbound/tutorial/map_test.cc`

- (a) Near-vertical terrain banks the plan's numbers produce, which read as smeared grid streaks: the start belt's south bank (~19 m over 4 m, x -270..-26) and the east and west flanks of the hills under B and C (~25 m over 8 m). Developer's call: clean region/structure walls, or softer skiable banks.
- (c) Stopper segments: bright seams still show between yawed boxes on pillar C (scene viewer `cd_band`); the 0.15 m `STOPPER_OVERLAP` leaves ~3 cm end faces on the outer side and the end segments run 0.15 m past their clock limits.
- (e) Summit sectors' inner edges are chords at 14.94 m against the 15 m crater circle (up to 6 cm lip in the cut band); no test samples a sector seam (add one at a multiple of 10 degrees).
- (f) The crater cut uses `TRENCH_CUT_CLEARANCE`; a neutral name would say what it does. One blank line missing between `regions()` and `box` in the generator.
- (g) Taste (art critic): the volcano reads as a faceted silo; B/C hills are boxy mesas; a V-groove between the volcano flank and the bowl near x 20; the roof rests only on room 4; a 1 m groove between the ceilings of rooms 1 and 2.

Done when each item is fixed or consciously dropped.
